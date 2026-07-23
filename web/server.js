// ============================================================================
//  PCBForge web server
//  Thin HTTP/API layer over the native pcbforge.exe generation engine.
//  Replaces the previous (unbuildable + broken) ASP.NET WebDashboard.
// ============================================================================

const express = require("express");
const path = require("path");
const os = require("os");
const fs = require("fs");
const { execFile } = require("child_process");
const crypto = require("crypto");

const app = express();
app.use(express.json({ limit: "1mb" }));
app.use(express.static(path.join(__dirname, "public")));

const ROOT = path.join(__dirname, "..");
const EXE = path.join(ROOT, process.platform === "win32" ? "pcbforge.exe" : "pcbforge");
const DB_PATH = path.join(ROOT, "pcbforge.db");
const WORK = path.join(os.tmpdir(), "pcbforge_work");
fs.mkdirSync(WORK, { recursive: true });

function runEngine(args, cb) {
  execFile(EXE, args, { cwd: WORK, maxBuffer: 32 * 1024 * 1024 }, (err, stdout, stderr) => {
    if (err && !stdout) return cb(err, null, stderr);
    try {
      cb(null, JSON.parse(stdout), stderr);
    } catch (e) {
      cb(new Error("Engine returned non-JSON output: " + e.message + "\n" + stdout.slice(0, 500)), null, stderr);
    }
  });
}

// Generate a design from a natural-language prompt.
app.post("/api/generate", (req, res) => {
  const prompt = (req.body && req.body.prompt ? String(req.body.prompt) : "").trim();
  if (!prompt) return res.status(400).json({ ok: false, error: "Prompt is required." });
  if (!fs.existsSync(EXE)) {
    return res.status(500).json({ ok: false, error: "Engine binary not found. Build it with `make` (or the g++ command in the README)." });
  }

  const outBase = "board_" + crypto.randomBytes(4).toString("hex");
  const args = ["generate", "--prompt", prompt, "--out", outBase, "--db", DB_PATH];

  runEngine(args, (err, json) => {
    if (err) return res.status(500).json({ ok: false, error: err.message });
    res.json(json);
  });
});

// The topology / circuit-template catalogue stored in the component DB.
app.get("/api/topologies", (req, res) => {
  runEngine(["db", "topologies", "--db", DB_PATH], (err, json) => {
    if (err) return res.status(500).json({ ok: false, error: err.message });
    res.json(json);
  });
});

// Component database stats.
app.get("/api/db", (req, res) => {
  runEngine(["db", "seed", "--db", DB_PATH], (err, json) => {
    if (err) return res.status(500).json({ ok: false, error: err.message });
    res.json(json);
  });
});

const PORT = process.env.PORT || 3000;
app.listen(PORT, () => {
  console.log(`PCBForge web platform running at http://localhost:${PORT}`);
  console.log(`Engine: ${EXE}`);
  console.log(`Database: ${DB_PATH}`);
});

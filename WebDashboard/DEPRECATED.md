# DEPRECATED — replaced by `../web` (Node.js)

This ASP.NET dashboard is no longer used by PCBForge.

Why it was replaced:

1. **It was broken.** `Program.cs` launched `parsernewb.exe --stream` and piped
   the uploaded file to the process's stdin. The native binary never
   implemented a `--stream` mode (it only read a path from `argv[1]` or an
   interactive prompt), so uploads always failed.
2. **It cannot be built here.** The dev environment has no .NET SDK / MSBuild.
3. **Two competing servers.** It overlapped with the native Winsock server in
   `web_dashboard.h`, and `main` blocked on that server, so control never
   returned to serve an HTTP response.

The replacement lives in **`../web`**: a Node.js/Express server that wraps the
new `pcbforge.exe generate|parse|db` JSON CLI. The engine now has a proper
non-interactive JSON interface, and the modern UI supports the full
prompt → PCB flow (not just schematic upload/analysis).

These files are kept only for historical reference.

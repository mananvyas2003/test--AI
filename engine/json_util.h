#pragma once
// ============================================================================
//  json_util.h
//  Tiny dependency-free JSON emitter. Keeps the CLI output clean and stable
//  for the Node web layer to consume.
// ============================================================================

#include <string>
#include <sstream>

namespace pcb
{
    namespace json
    {
        inline std::string Escape(const std::string& in)
        {
            std::string out;
            out.reserve(in.size() + 8);
            for (char c : in)
            {
                switch (c)
                {
                case '\\': out += "\\\\"; break;
                case '"':  out += "\\\""; break;
                case '\b': out += "\\b";  break;
                case '\f': out += "\\f";  break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20)
                    {
                        char buf[8];
                        snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    }
                    else
                    {
                        out += c;
                    }
                }
            }
            return out;
        }

        inline std::string Str(const std::string& s)
        {
            return "\"" + Escape(s) + "\"";
        }

        inline std::string Num(double v)
        {
            std::ostringstream ss;
            // Trim trailing zeros for readability while staying valid JSON.
            ss << v;
            return ss.str();
        }
    }
}

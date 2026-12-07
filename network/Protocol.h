#ifndef BIDSPHERE_PROTOCOL_H
#define BIDSPHERE_PROTOCOL_H

#include <sstream>
#include <string>
#include <vector>

namespace bidsphere
{

/**
 * Text-based newline-framed protocol for local Winsock2 TCP communication.
 *
 * SECURITY NOTE: Prototype protocol bound to 127.0.0.1 without TLS or signed tokens.
 * Do not expose on public networks without transport encryption and session tokens.
 */
namespace protocol
{

inline std::vector<std::string> splitPipe(const std::string& line)
{
    std::vector<std::string> parts;
    std::stringstream ss(line);
    std::string item;
    while (std::getline(ss, item, '|'))
    {
        parts.push_back(item);
    }
    if (!line.empty() && line.back() == '|')
    {
        parts.push_back("");
    }
    return parts;
}

inline std::string sanitizeField(std::string value)
{
    for (char& c : value)
    {
        if (c == '|' || c == '\n' || c == '\r')
        {
            c = ' ';
        }
    }
    return value;
}

} // namespace protocol

} // namespace bidsphere

#endif

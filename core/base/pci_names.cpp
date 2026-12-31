#include "core/base/pci_names.h"

#include "core/base/parse.h"

#include <fstream>

namespace argussweep {
namespace {

// "0x1002" -> "1002", as the list of names writes it.
std::string_view withoutPrefix(std::string_view id) { return id.starts_with("0x") ? id.substr(2) : id; }

}  // namespace

std::string pciName(const std::string& idsFile, std::string_view vendor, std::string_view device)
{
    vendor = withoutPrefix(vendor);
    device = withoutPrefix(device);
    std::string fallback = "PCI " + std::string(vendor) + ":" + std::string(device);
    if (vendor.empty() || device.empty())
        return fallback;

    // Line by line: the file is over a megabyte and only one line of it is needed.
    std::ifstream file(idsFile);
    std::string line;
    bool inVendor = false;
    while (std::getline(file, line)) {
        if (line.empty() || line.front() == '#')
            continue;
        const std::string_view text(line);
        if (text.front() != '\t') {
            if (inVendor)
                break;
            inVendor = text.starts_with(vendor);
        } else if (inVendor && text.size() > 1 && text[1] != '\t' && text.substr(1).starts_with(device)) {
            return cleanText(trim(text.substr(1 + device.size())), 128);
        }
    }
    return fallback;
}

std::string amdGraphicsName(const std::string& namesFile, std::string_view device, std::string_view revision, std::string_view processor)
{
    constexpr std::string_view kMaker = "AMD ";
    const auto same = [](std::string_view listed, std::string_view id) {
        const auto wanted = parseNumber<unsigned>(withoutPrefix(id), 16);
        return wanted && parseNumber<unsigned>(trim(listed), 16) == wanted;
    };
    std::ifstream file(namesFile);
    std::string line, sibling;
    while (std::getline(file, line)) {  // "15BF,\tC1,\tAMD Radeon 780M"
        const std::string_view text(line);
        const std::size_t first = text.find(','), second = text.find(',', first + 1);
        if (text.starts_with('#') || second == std::string_view::npos || !same(text.substr(0, first), device))
            continue;
        const std::string_view name = trim(text.substr(second + 1));
        if (same(text.substr(first + 1, second - first - 1), revision))
            return cleanText(name, 128);
        if (name.starts_with(kMaker) && processor.contains(name.substr(kMaker.size())))
            sibling = cleanText(name, 128);
    }
    return sibling;
}

}  // namespace argussweep

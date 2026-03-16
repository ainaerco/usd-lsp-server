#include "color_provider.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace
{
/** Parse (r, g, b) or (r, g, b, a) into LspColor. Returns true if valid. */
bool parseColorTuple(const std::string& value, LspColor& out)
{
    std::string s = value;
    while(!s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.erase(0, 1);
    while(!s.empty() && (s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    if(s.size() < 2 || s.front() != '(' || s.back() != ')')
        return false;
    s = s.substr(1, s.size() - 2);
    std::vector<double> comps;
    std::istringstream iss(s);
    std::string part;
    while(std::getline(iss, part, ','))
    {
        while(!part.empty() && (part.front() == ' ' || part.front() == '\t'))
            part.erase(0, 1);
        while(!part.empty() && (part.back() == ' ' || part.back() == '\t'))
            part.pop_back();
        if(part.empty())
            return false;
        char* end = nullptr;
        double v = std::strtod(part.c_str(), &end);
        if(end != part.c_str() + part.size())
            return false;
        comps.push_back(v);
    }
    if(comps.size() != 3 && comps.size() != 4)
        return false;
    out.red = std::max(0., std::min(1., comps[0]));
    out.green = std::max(0., std::min(1., comps[1]));
    out.blue = std::max(0., std::min(1., comps[2]));
    out.alpha = comps.size() == 4 ? std::max(0., std::min(1., comps[3])) : 1.;
    return true;
}

/** Format a float for USDA (reasonable precision, strip trailing zeros). */
std::string formatComponent(double c)
{
    if(c == 0.)
        return "0";
    if(c == 1.)
        return "1";
    std::ostringstream oss;
    oss.precision(6);
    oss << c;
    std::string s = oss.str();
    if(s.find('e') != std::string::npos)
        return s;
    std::size_t last = s.find_last_not_of('0');
    if(last != std::string::npos && last + 1 < s.size() && s[last] == '.')
        return s.substr(0, last + 2);
    if(last != std::string::npos && s[last] != '.')
        return s.substr(0, last + 1);
    return s;
}
} // namespace

std::vector<ColorInfo> getDocumentColors(const DocumentSymbols& symbols, const std::string& text)
{
    (void)text;
    std::vector<ColorInfo> result;
    for(const PropertySymbol& prop : symbols.properties)
    {
        const std::string& type = prop.propertyType();
        if(type != "color3f" && type != "color4f")
            continue;
        if(!prop.valueRange().has_value() || !prop.defaultValue().has_value())
            continue;
        LspColor color;
        if(!parseColorTuple(*prop.defaultValue(), color))
            continue;
        ColorInfo info;
        info.range = *prop.valueRange();
        info.color = color;
        result.push_back(std::move(info));
    }
    return result;
}

std::vector<ColorPresentation> getColorPresentations(const LspColor& color, const TextRange& range)
{
    std::string label;
    if(color.alpha >= 0.9999 && color.alpha <= 1.0001)
        label = "(" + formatComponent(color.red) + ", " + formatComponent(color.green) + ", " +
                formatComponent(color.blue) + ")";
    else
        label = "(" + formatComponent(color.red) + ", " + formatComponent(color.green) + ", " +
                formatComponent(color.blue) + ", " + formatComponent(color.alpha) + ")";

    TextEdit edit;
    edit.startLine = range.startLine;
    edit.startColumn = range.startColumn;
    edit.endLine = range.endLine;
    edit.endColumn = range.endColumn;
    edit.newText = label;

    ColorPresentation pres;
    pres.label = std::move(label);
    pres.textEdit = std::move(edit);
    return {std::move(pres)};
}

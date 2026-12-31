#include "packetSchema.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{

int parseIntOrHex(const json& j, int defaultVal = 0)
{
    if (j.is_number_integer())
    {
        return j.get<int>();
    }
    if (j.is_string())
    {
        std::string s = j.get<std::string>();
        if (s.empty()) return defaultVal;
        try
        {
            return std::stoi(s, nullptr, 0);
        }
        catch (...)
        {
            return defaultVal;
        }
    }
    return defaultVal;
}

double parseDoubleOrHex(const json& j, bool& ok)
{
    ok = false;
    if (j.is_number())
    {
        ok = true;
        return j.get<double>();
    }
    if (j.is_string())
    {
        std::string s = j.get<std::string>();
        if (s.empty()) return 0.0;
        try
        {
            if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
            {
                ok = true;
                return static_cast<double>(std::stoull(s, nullptr, 16));
            }
            ok = true;
            return std::stod(s);
        }
        catch (...)
        {
            return 0.0;
        }
    }
    return 0.0;
}

bool matchesDoNotUse(double rawVal, const fieldDef& f)
{
    if (!std::isfinite(rawVal))
    {
        return true;
    }
    if (f.doNotUseValues.empty())
    {
        return false;
    }
    const bool isFloat = (f.type == fieldDataType::f32 || f.type == fieldDataType::f64 || f.offset < 0);
    for (double dnu : f.doNotUseValues)
    {
        if (isFloat)
        {
            double tol = std::max(1e-12, std::fabs(dnu) * 1e-6);
            if (std::fabs(rawVal - dnu) <= tol)
            {
                return true;
            }
        }
        else
        {
            if (rawVal == dnu)
            {
                return true;
            }
        }
    }
    return false;
}

fieldDataType parseFieldType(const std::string& s)
{
    if (s == "u8")    return fieldDataType::u8;
    if (s == "u16")   return fieldDataType::u16;
    if (s == "u32")   return fieldDataType::u32;
    if (s == "u64")   return fieldDataType::u64;
    if (s == "i8")    return fieldDataType::i8;
    if (s == "i16")   return fieldDataType::i16;
    if (s == "i32")   return fieldDataType::i32;
    if (s == "i64")   return fieldDataType::i64;
    if (s == "f32")   return fieldDataType::f32;
    if (s == "f64")   return fieldDataType::f64;
    if (s == "bits")  return fieldDataType::bits;
    if (s == "ascii") return fieldDataType::ascii;
    return fieldDataType::none;
}

template <typename T>
T readScalar(const uint8_t* ptr, bool bigEndian)
{
    uint8_t buf[sizeof(T)];
    if (bigEndian)
    {
        for (size_t i = 0; i < sizeof(T); ++i)
        {
            buf[i] = ptr[sizeof(T) - 1 - i];
        }
    }
    else
    {
        std::memcpy(buf, ptr, sizeof(T));
    }
    T val{};
    std::memcpy(&val, buf, sizeof(T));
    return val;
}

size_t scalarByteSize(fieldDataType t)
{
    switch (t)
    {
    case fieldDataType::u8:
    case fieldDataType::i8:  return 1;
    case fieldDataType::u16:
    case fieldDataType::i16: return 2;
    case fieldDataType::u32:
    case fieldDataType::i32:
    case fieldDataType::f32: return 4;
    case fieldDataType::u64:
    case fieldDataType::i64:
    case fieldDataType::f64: return 8;
    default: return 0;
    }
}

double readFieldNumeric(const uint8_t* base, size_t maxLen, const fieldDef& f, int elemIdx, bool& ok)
{
    ok = false;
    if (f.offset < 0)
    {
        return 0.0;
    }
    size_t off = static_cast<size_t>(f.offset);
    if (f.type == fieldDataType::bits)
    {
        size_t bytesNeeded = static_cast<size_t>((f.bitMsb / 8) + 1);
        if (bytesNeeded == 3) bytesNeeded = 4;
        if (off + bytesNeeded > maxLen)
        {
            return 0.0;
        }
        uint32_t rawBits = 0;
        if (bytesNeeded == 1)      rawBits = readScalar<uint8_t>(base + off, f.bigEndian);
        else if (bytesNeeded == 2) rawBits = readScalar<uint16_t>(base + off, f.bigEndian);
        else                       rawBits = readScalar<uint32_t>(base + off, f.bigEndian);
        uint32_t mask = 0;
        for (int b = f.bitLsb; b <= f.bitMsb && b < 32; ++b)
        {
            mask |= (1u << b);
        }
        ok = true;
        double bv = static_cast<double>((rawBits & mask) >> f.bitLsb);
        if (matchesDoNotUse(bv, f))
        {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return bv;
    }

    size_t sz = scalarByteSize(f.type);
    if (sz == 0)
    {
        return 0.0;
    }
    size_t elemOff = off + static_cast<size_t>(elemIdx) * sz;
    if (elemOff + sz > maxLen)
    {
        return 0.0;
    }
    double v = 0.0;
    switch (f.type)
    {
    case fieldDataType::u8:  v = static_cast<double>(readScalar<uint8_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::u16: v = static_cast<double>(readScalar<uint16_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::u32: v = static_cast<double>(readScalar<uint32_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::u64: v = static_cast<double>(readScalar<uint64_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::i8:  v = static_cast<double>(readScalar<int8_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::i16: v = static_cast<double>(readScalar<int16_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::i32: v = static_cast<double>(readScalar<int32_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::i64: v = static_cast<double>(readScalar<int64_t>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::f32: v = static_cast<double>(readScalar<float>(base + elemOff, f.bigEndian)); break;
    case fieldDataType::f64: v = readScalar<double>(base + elemOff, f.bigEndian); break;
    default: break;
    }
    ok = true;
    if (matchesDoNotUse(v, f))
    {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return (v * f.a + f.b) * f.scale;
}

fieldDef parseFieldDef(const json& jf, bool defaultBigEndian, std::vector<std::string>* warnings)
{
    fieldDef f;
    f.name = jf.value("name", "");
    f.offset = jf.value("offset", -1);
    f.type = parseFieldType(jf.value("type", ""));
    if (jf.contains("bitRange") && jf["bitRange"].is_array() && jf["bitRange"].size() == 2)
    {
        f.bitMsb = jf["bitRange"][0].get<int>();
        f.bitLsb = jf["bitRange"][1].get<int>();
    }
    f.count = std::max(1, jf.value("count", 1));
    f.a = jf.value("a", 1.0);
    f.b = jf.value("b", 0.0);
    f.scale = jf.value("scale", 1.0);
    f.unit = jf.value("unit", "");
    f.dispUnit = jf.value("dispUnit", f.unit);
    f.item = itemTypeFromString(jf.value("item", "UNKNOWN"));
    f.timeDomain = jf.value("timeDomain", defaultTimeDomainForItem(f.item));
    f.format = jf.value("format", "");
    f.hidden = jf.value("hidden", false) || f.format.empty();
    if (jf.contains("endian"))
    {
        f.bigEndian = (jf["endian"].get<std::string>() == "big");
    }
    else
    {
        f.bigEndian = defaultBigEndian;
    }
    const char* dnuKey = jf.contains("doNotUse") ? "doNotUse" : (jf.contains("DoNotUse") ? "DoNotUse" : nullptr);
    if (dnuKey)
    {
        const json& jd = jf[dnuKey];
        if (jd.is_array())
        {
            for (const auto& elem : jd)
            {
                bool ok = false;
                double v = parseDoubleOrHex(elem, ok);
                if (ok) f.doNotUseValues.push_back(v);
            }
        }
        else
        {
            bool ok = false;
            double v = parseDoubleOrHex(jd, ok);
            if (ok) f.doNotUseValues.push_back(v);
        }
    }
    if (jf.contains("expr") && jf["expr"].is_string())
    {
        f.exprSource = jf["expr"].get<std::string>();
        if (!f.exprSource.empty())
        {
            auto ce = std::make_shared<compiledExpression>();
            std::string err;
            if (ce->compile(f.exprSource, &err))
            {
                f.compiledExpr = ce;
            }
            else if (warnings)
            {
                warnings->push_back("Failed to compile expr for field '" + f.name + "': " + err);
            }
        }
    }
    return f;
}

std::string replaceTemplateVar(const std::string& input, const std::string& varName, int value)
{
    std::string token = "{" + varName + "}";
    std::string out = input;
    std::string valStr = std::to_string(value);
    size_t pos = 0;
    while ((pos = out.find(token, pos)) != std::string::npos)
    {
        out.replace(pos, token.size(), valStr);
        pos += valStr.size();
    }
    return out;
}

} // namespace

void packetDef::buildColumns()
{
    columns.clear();
    for (const auto& f : fields)
    {
        if (f.hidden)
        {
            continue;
        }
        if (f.count > 1 && f.type != fieldDataType::ascii)
        {
            for (int i = 0; i < f.count; ++i)
            {
                columnMeta cm;
                cm.name = f.name + "_" + std::to_string(i);
                cm.unit = f.dispUnit;
                cm.format = f.format;
                cm.item = f.item;
                cm.timeDomain = f.timeDomain;
                columns.push_back(cm);
            }
        }
        else
        {
            columnMeta cm;
            cm.name = f.name;
            cm.unit = f.dispUnit;
            cm.format = f.format;
            cm.item = f.item;
            cm.timeDomain = f.timeDomain;
            columns.push_back(cm);
        }
    }

    if (!repeatBlocks.empty())
    {
        columnMeta recCol;
        recCol.name = "recIdx";
        recCol.format = "%d";
        recCol.isRepeatColumn = true;
        recCol.isRecordIndex = true;
        columns.push_back(recCol);

        for (const auto& blk : repeatBlocks)
        {
            for (const auto& f : blk.fields)
            {
                if (f.hidden)
                {
                    continue;
                }
                if (f.count > 1 && f.type != fieldDataType::ascii)
                {
                    for (int i = 0; i < f.count; ++i)
                    {
                        columnMeta cm;
                        cm.name = blk.name.empty() ? (f.name + "_" + std::to_string(i))
                                                   : (blk.name + "." + f.name + "_" + std::to_string(i));
                        cm.unit = f.dispUnit;
                        cm.format = f.format;
                        cm.item = f.item;
                        cm.timeDomain = f.timeDomain;
                        cm.isRepeatColumn = true;
                        columns.push_back(cm);
                    }
                }
                else
                {
                    columnMeta cm;
                    cm.name = blk.name.empty() ? f.name : (blk.name + "." + f.name);
                    cm.unit = f.dispUnit;
                    cm.format = f.format;
                    cm.item = f.item;
                    cm.timeDomain = f.timeDomain;
                    cm.isRepeatColumn = true;
                    columns.push_back(cm);
                }
            }
        }
    }
}

int packetDef::lookupItem(itemType item, int startCol) const
{
    for (int i = std::max(0, startCol); i < static_cast<int>(columns.size()); ++i)
    {
        if (columns[i].item == item)
        {
            return i;
        }
    }
    return -1;
}

std::string packetSchemaDecoder::formatValue(const std::string& fmt, const exprValue& val)
{
    if (val.isString)
    {
        return val.text;
    }
    if (!std::isfinite(val.number))
    {
        return "";
    }
    if (fmt.empty())
    {
        return "";
    }
    char buf[128];
    // Detect integer format specifiers
    bool isIntFmt = (fmt.find('d') != std::string::npos ||
                     fmt.find('i') != std::string::npos ||
                     fmt.find('u') != std::string::npos ||
                     fmt.find('x') != std::string::npos ||
                     fmt.find('X') != std::string::npos);
    bool isLong = (fmt.find("ld") != std::string::npos || fmt.find("lu") != std::string::npos ||
                   fmt.find("lx") != std::string::npos || fmt.find("lX") != std::string::npos);
    if (isIntFmt)
    {
        if (fmt.find('u') != std::string::npos || fmt.find('x') != std::string::npos || fmt.find('X') != std::string::npos)
        {
            if (isLong)
            {
                std::snprintf(buf, sizeof(buf), fmt.c_str(), static_cast<unsigned long>(val.number));
            }
            else
            {
                std::snprintf(buf, sizeof(buf), fmt.c_str(), static_cast<unsigned int>(val.number));
            }
        }
        else
        {
            if (isLong)
            {
                std::snprintf(buf, sizeof(buf), fmt.c_str(), static_cast<long>(val.number));
            }
            else
            {
                std::snprintf(buf, sizeof(buf), fmt.c_str(), static_cast<int>(val.number));
            }
        }
    }
    else
    {
        std::snprintf(buf, sizeof(buf), fmt.c_str(), val.number);
    }
    return std::string(buf);
}

int packetSchemaDecoder::countRepeatRows(const packetDef& def, const uint8_t* raw, size_t length)
{
    if (def.repeatBlocks.empty())
    {
        return 1;
    }
    if (!raw || length < static_cast<size_t>(def.rawOffset))
    {
        return 1;
    }

    const uint8_t* payload = raw + def.rawOffset;
    const size_t payloadLen = length - static_cast<size_t>(def.rawOffset);

    std::unordered_map<std::string, exprValue> vars;
    exprContext ctx;
    ctx.variables = &vars;
    ctx.raw = raw;
    ctx.rawLength = length;
    ctx.rawOffset = static_cast<size_t>(def.rawOffset);

    for (const auto& f : def.fields)
    {
        if (f.offset >= 0 && f.type != fieldDataType::ascii)
        {
            bool ok = false;
            double v = readFieldNumeric(payload, payloadLen, f, 0, ok);
            if (ok)
            {
                vars[f.name] = exprValue::fromNumber(v);
            }
        }
        if (f.compiledExpr)
        {
            vars[f.name] = f.compiledExpr->evaluate(ctx);
        }
    }

    int maxRows = 1;
    for (const auto& blk : def.repeatBlocks)
    {
        if (blk.stride <= 0 || blk.offset < 0)
        {
            continue;
        }
        int n = 0;
        if (blk.compiledCountExpr)
        {
            n = static_cast<int>(blk.compiledCountExpr->evaluate(ctx).number);
        }
        else
        {
            auto it = vars.find(blk.countField);
            if (it != vars.end())
            {
                n = static_cast<int>(it->second.number);
            }
        }
        if (n < 0) n = 0;
        // Strict bounds check: rawOffset + blk.offset + n * blk.stride <= length
        size_t startBytes = static_cast<size_t>(def.rawOffset) + static_cast<size_t>(blk.offset);
        if (startBytes >= length)
        {
            n = 0;
        }
        else
        {
            size_t maxFit = (length - startBytes) / static_cast<size_t>(blk.stride);
            if (static_cast<size_t>(n) > maxFit)
            {
                n = static_cast<int>(maxFit);
            }
        }
        if (n > maxRows)
        {
            maxRows = n;
        }
    }
    return std::max(1, maxRows);
}

bool packetSchemaDecoder::decodeRow(const packetDef& def,
                                    const uint8_t* raw,
                                    size_t length,
                                    int recordIndex,
                                    decodedRow& outRow,
                                    bool formatStrings)
{
    outRow.values.clear();
    outRow.formatted.clear();
    if (!raw || length < static_cast<size_t>(def.rawOffset))
    {
        return false;
    }

    const uint8_t* payload = raw + def.rawOffset;
    const size_t payloadLen = length - static_cast<size_t>(def.rawOffset);

    std::unordered_map<std::string, exprValue> vars;
    exprContext ctx;
    ctx.variables = &vars;
    ctx.raw = raw;
    ctx.rawLength = length;
    ctx.rawOffset = static_cast<size_t>(def.rawOffset);

    outRow.values.reserve(def.columns.size());
    if (formatStrings)
    {
        outRow.formatted.reserve(def.columns.size());
    }

    auto emitField = [&](const uint8_t* base, size_t maxLen, const fieldDef& f)
    {
        if (f.type == fieldDataType::ascii)
        {
            exprValue val;
            if (f.compiledExpr)
            {
                val = f.compiledExpr->evaluate(ctx);
            }
            else if (f.offset >= 0 && static_cast<size_t>(f.offset) < maxLen)
            {
                size_t avail = std::min(static_cast<size_t>(f.count), maxLen - static_cast<size_t>(f.offset));
                std::string s(reinterpret_cast<const char*>(base + f.offset), avail);
                while (!s.empty() && s.back() == '\0') s.pop_back();
                val = exprValue::fromString(s);
            }
            else
            {
                val = exprValue::fromString("");
            }
            vars[f.name] = val;
            if (!f.hidden)
            {
                outRow.values.push_back(val);
                if (formatStrings)
                {
                    outRow.formatted.push_back(formatValue(f.format, val));
                }
            }
            return;
        }

        if (f.count > 1)
        {
            for (int i = 0; i < f.count; ++i)
            {
                bool ok = false;
                double v = readFieldNumeric(base, maxLen, f, i, ok);
                exprValue val = exprValue::fromNumber(v);
                vars[f.name + "_" + std::to_string(i)] = val;
                if (!f.hidden)
                {
                    outRow.values.push_back(val);
                    if (formatStrings)
                    {
                        outRow.formatted.push_back(formatValue(f.format, val));
                    }
                }
            }
            return;
        }

        exprValue val = exprValue::fromNumber(0.0);
        if (f.offset >= 0)
        {
            bool ok = false;
            double v = readFieldNumeric(base, maxLen, f, 0, ok);
            val = exprValue::fromNumber(v);
            vars[f.name] = val;
        }
        if (f.compiledExpr)
        {
            val = f.compiledExpr->evaluate(ctx);
            if (!val.isString)
            {
                if (matchesDoNotUse(val.number, f))
                {
                    val.number = std::numeric_limits<double>::quiet_NaN();
                }
                else if (f.scale != 1.0 && f.offset < 0)
                {
                    val.number *= f.scale;
                }
            }
            vars[f.name] = val;
        }
        if (!f.hidden)
        {
            outRow.values.push_back(val);
            if (formatStrings)
            {
                outRow.formatted.push_back(formatValue(f.format, val));
            }
        }
    };

    // Decode fixed fields
    for (const auto& f : def.fields)
    {
        emitField(payload, payloadLen, f);
    }

    // Decode repeating block record
    if (!def.repeatBlocks.empty())
    {
        exprValue recVal = exprValue::fromNumber(static_cast<double>(recordIndex));
        outRow.values.push_back(recVal);
        if (formatStrings)
        {
            outRow.formatted.push_back(std::to_string(recordIndex));
        }

        for (const auto& blk : def.repeatBlocks)
        {
            size_t recStart = static_cast<size_t>(def.rawOffset) +
                              static_cast<size_t>(blk.offset) +
                              static_cast<size_t>(recordIndex) * static_cast<size_t>(blk.stride);
            bool inBounds = (recordIndex >= 0 && blk.stride > 0 &&
                             recStart + static_cast<size_t>(blk.stride) <= length);
            const uint8_t* recBase = inBounds ? (raw + recStart) : nullptr;
            size_t recLen = inBounds ? static_cast<size_t>(blk.stride) : 0;

            for (const auto& f : blk.fields)
            {
                if (!inBounds)
                {
                    if (!f.hidden)
                    {
                        int n = (f.count > 1 && f.type != fieldDataType::ascii) ? f.count : 1;
                        for (int i = 0; i < n; ++i)
                        {
                            outRow.values.push_back(exprValue::fromNumber(0.0));
                            if (formatStrings)
                            {
                                outRow.formatted.push_back("");
                            }
                        }
                    }
                    continue;
                }
                emitField(recBase, recLen, f);
            }
        }
    }

    return true;
}

schemaRegistry::schemaRegistry() = default;

void schemaRegistry::clear()
{
    byKey_.clear();
    byName_.clear();
}

std::string schemaRegistry::makeKey(const std::string& protocol, int classId, int packetId)
{
    return protocol + ":" + std::to_string(classId) + ":" + std::to_string(packetId);
}

bool schemaRegistry::loadDirectory(const std::string& dirPath, std::vector<std::string>* warnings)
{
    return loadDirectoriesWithOverride(dirPath, "", warnings);
}

bool schemaRegistry::loadDirectoriesWithOverride(const std::string& baseDirPath,
                                                 const std::string& overrideDirPath,
                                                 std::vector<std::string>* warnings)
{
    std::error_code ec;
    std::map<std::string, std::string> resolvedFiles;

    auto scanDir = [&](const std::string& dir)
    {
        if (dir.empty() || !fs::exists(dir, ec))
        {
            return;
        }
        fs::path rootPath(dir);
        for (const auto& entry : fs::recursive_directory_iterator(rootPath, ec))
        {
            if (!entry.is_regular_file())
            {
                continue;
            }
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".json" || ext == ".jsonc")
            {
                std::string rel = fs::relative(entry.path(), rootPath, ec).generic_string();
                resolvedFiles[rel] = entry.path().string();
            }
        }
    };

    // First collect base definitions, then replace/add any matching relative paths from overrideDirPath
    scanDir(baseDirPath);
    scanDir(overrideDirPath);

    bool anyLoaded = false;
    for (const auto& kv : resolvedFiles)
    {
        if (loadFile(kv.second, warnings))
        {
            anyLoaded = true;
        }
    }
    return anyLoaded;
}

bool schemaRegistry::loadFile(const std::string& filePath, std::vector<std::string>* warnings)
{
    std::ifstream ifs(filePath);
    if (!ifs.is_open())
    {
        if (warnings) warnings->push_back("Cannot open definition file: " + filePath);
        return false;
    }

    json root;
    try
    {
        // Allow JSONC comments (ignore_comments = true)
        root = json::parse(ifs, nullptr, true, true);
    }
    catch (const std::exception& e)
    {
        if (warnings) warnings->push_back("JSONC parse error in " + filePath + ": " + e.what());
        return false;
    }

    std::string protocol = root.value("protocol", "");
    int rawOffset = root.value("rawOffset", 0);
    bool defaultBigEndian = (root.value("endian", "little") == "big");

    if (!root.contains("packets") || !root["packets"].is_array())
    {
        return false;
    }

    for (const auto& jp : root["packets"])
    {
        std::string baseName = jp.value("name", "");
        int baseClassId = parseIntOrHex(jp.contains("classId") ? jp["classId"] : json(0), 0);
        int basePacketId = parseIntOrHex(jp.contains("packetId") ? jp["packetId"] : json(0), 0);
        int pktRawOffset = jp.value("rawOffset", rawOffset);
        bool pktBigEndian = jp.contains("endian") ? (jp["endian"].get<std::string>() == "big") : defaultBigEndian;

        int repeatCount = 1;
        int idStep = 1;
        std::string repeatVar = "i";
        if (jp.contains("repeat") && jp["repeat"].is_object())
        {
            repeatVar = jp["repeat"].value("var", "i");
            repeatCount = std::max(1, jp["repeat"].value("count", 1));
            idStep = jp["repeat"].value("idStep", 1);
        }

        for (int r = 0; r < repeatCount; ++r)
        {
            auto def = std::make_shared<packetDef>();
            def->protocol = protocol;
            def->name = (repeatCount > 1) ? replaceTemplateVar(baseName, repeatVar, r) : baseName;
            def->classId = baseClassId;
            def->packetId = basePacketId + r * idStep;
            def->rawOffset = pktRawOffset;
            def->bigEndian = pktBigEndian;

            if (jp.contains("fields") && jp["fields"].is_array())
            {
                for (const auto& jf : jp["fields"])
                {
                    def->fields.push_back(parseFieldDef(jf, pktBigEndian, warnings));
                }
            }
            if (jp.contains("repeatBlocks") && jp["repeatBlocks"].is_array())
            {
                for (const auto& jb : jp["repeatBlocks"])
                {
                    repeatBlockDef blk;
                    blk.name = jb.value("name", "");
                    blk.offset = jb.value("offset", 0);
                    blk.countField = jb.value("countField", "");
                    blk.stride = jb.value("stride", 0);
                    if (!blk.countField.empty())
                    {
                        auto ce = std::make_shared<compiledExpression>();
                        std::string err;
                        if (ce->compile(blk.countField, &err))
                        {
                            blk.compiledCountExpr = ce;
                        }
                    }
                    if (jb.contains("fields") && jb["fields"].is_array())
                    {
                        for (const auto& jf : jb["fields"])
                        {
                            blk.fields.push_back(parseFieldDef(jf, pktBigEndian, warnings));
                        }
                    }
                    def->repeatBlocks.push_back(std::move(blk));
                }
            }

            def->buildColumns();
            byKey_[makeKey(def->protocol, def->classId, def->packetId)] = def;
            byName_[def->name] = def;
        }
    }

    return true;
}

const packetDef* schemaRegistry::find(const std::string& protocol, int classId, int packetId) const
{
    auto it = byKey_.find(makeKey(protocol, classId, packetId));
    if (it != byKey_.end())
    {
        return it->second.get();
    }
    return nullptr;
}

const packetDef* schemaRegistry::findByName(const std::string& name) const
{
    auto it = byName_.find(name);
    if (it != byName_.end())
    {
        return it->second.get();
    }
    return nullptr;
}

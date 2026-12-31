#ifndef PACKET_SCHEMA_H__
#define PACKET_SCHEMA_H__

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "expressionEvaluator.h"
#include "itemTypes.h"

enum class fieldDataType
{
    none,
    u8,
    u16,
    u32,
    u64,
    i8,
    i16,
    i32,
    i64,
    f32,
    f64,
    bits,
    ascii
};

struct fieldDef
{
    std::string name;
    int offset = -1; // Relative to rawOffset (or block record start); -1 for computed
    fieldDataType type = fieldDataType::none;
    int bitMsb = 0;
    int bitLsb = 0;
    int count = 1; // Fixed array length
    double a = 1.0;
    double b = 0.0;
    double scale = 1.0;
    std::string unit;
    std::string dispUnit;
    itemType item = itemType::unknown;
    std::string timeDomain;
    std::string format;
    bool hidden = false;
    bool bigEndian = false;
    std::vector<double> doNotUseValues;
    std::string exprSource;
    std::shared_ptr<compiledExpression> compiledExpr;
};

struct repeatBlockDef
{
    std::string name;
    int offset = 0; // Start offset of first record relative to rawOffset
    std::string countField;
    std::shared_ptr<compiledExpression> compiledCountExpr;
    int stride = 0;
    std::vector<fieldDef> fields;
};

struct columnMeta
{
    std::string name;
    std::string unit;
    std::string format;
    itemType item = itemType::unknown;
    std::string timeDomain;
    bool isRepeatColumn = false;
    bool isRecordIndex = false;
};

struct packetDef
{
    std::string protocol;
    std::string name;
    int classId = 0;
    int packetId = 0;
    int rawOffset = 0;
    bool bigEndian = false;
    std::vector<fieldDef> fields;
    std::vector<repeatBlockDef> repeatBlocks;
    std::vector<columnMeta> columns;

    void buildColumns();
    int lookupItem(itemType item, int startCol = 0) const;
    bool hasRepeatBlocks() const { return !repeatBlocks.empty(); }
};

struct decodedRow
{
    std::vector<exprValue> values;
    std::vector<std::string> formatted;
};

class packetSchemaDecoder
{
public:
    static int countRepeatRows(const packetDef& def, const uint8_t* raw, size_t length);

    static bool decodeRow(const packetDef& def,
                          const uint8_t* raw,
                          size_t length,
                          int recordIndex,
                          decodedRow& outRow,
                          bool formatStrings = true);

    static std::string formatValue(const std::string& fmt, const exprValue& val);
};

class schemaRegistry
{
public:
    schemaRegistry();

    void clear();
    bool loadDirectory(const std::string& dirPath, std::vector<std::string>* warnings = nullptr);
    bool loadDirectoriesWithOverride(const std::string& baseDirPath,
                                     const std::string& overrideDirPath,
                                     std::vector<std::string>* warnings = nullptr);
    bool loadFile(const std::string& filePath, std::vector<std::string>* warnings = nullptr);

    const packetDef* find(const std::string& protocol, int classId, int packetId) const;
    const packetDef* findByName(const std::string& name) const;
    size_t packetCount() const { return byKey_.size(); }

private:
    static std::string makeKey(const std::string& protocol, int classId, int packetId);
    std::unordered_map<std::string, std::shared_ptr<packetDef>> byKey_;
    std::unordered_map<std::string, std::shared_ptr<packetDef>> byName_;
};

#endif // PACKET_SCHEMA_H__

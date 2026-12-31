#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#include "decoders/crc16.h"
#include "decoders/mpx.h"
#include "logDecoder.h"
#include "schema/expressionEvaluator.h"
#include "schema/packetSchema.h"
#include "time/timeSyncGraph.h"
#include "../plugins/common/w2PacketWriter.h"

static void appendUbxChecksum(std::vector<uint8_t>& pkt)
{
    uint8_t a = 0;
    uint8_t b = 0;
    for (size_t i = 2; i < pkt.size(); ++i)
    {
        a = static_cast<uint8_t>(a + pkt[i]);
        b = static_cast<uint8_t>(b + a);
    }
    pkt.push_back(a);
    pkt.push_back(b);
}

static void testExpressions()
{
    std::unordered_map<std::string, exprValue> vars;
    vars["fix"] = exprValue::fromNumber(3);
    vars["flags"] = exprValue::fromNumber(0x83); // gnssFixOK | diffSoln | fixed
    vars["yaw"] = exprValue::fromNumber(30.0);

    exprContext ctx;
    ctx.variables = &vars;

    compiledExpression e1;
    std::string err;
    assert(e1.compile("nav_pvt_sol(fix, flags) == 4 ? 100 : 0", &err));
    assert(e1.evaluate(ctx).number == 100.0);

    compiledExpression e2;
    assert(e2.compile("enu_yaw_deg(yaw) + (1 << 2)", &err));
    assert(std::fabs(e2.evaluate(ctx).number - 64.0) < 1e-9);

    compiledExpression e3;
    assert(e3.compile("icm42688_extend20(0xFFFF, 0xF)", &err));
    assert(e3.evaluate(ctx).number == -1.0);

    std::cout << "[PASS] testExpressions\n";
}

static void testSchemaAndVarLen()
{
    schemaRegistry reg;
    std::vector<std::string> warnings;
    bool loaded = reg.loadDirectory("definitions", &warnings);
    assert(loaded);
    std::cout << "Loaded " << reg.packetCount() << " packet schemas (" << warnings.size() << " warnings)\n";
    assert(reg.packetCount() >= 250);

    const packetDef* rawx = reg.find("UBX", 0x02, 0x15);
    assert(rawx != nullptr);
    assert(rawx->hasRepeatBlocks());

    // Construct synthetic UBX-RXM-RAWX with 3 measurements (16 + 3*32 = 112 bytes payload)
    std::vector<uint8_t> pkt(6 + 16 + 3 * 32, 0);
    pkt[0] = 0xb5;
    pkt[1] = 0x62;
    pkt[2] = 0x02;
    pkt[3] = 0x15;
    uint16_t payLen = 16 + 3 * 32;
    std::memcpy(&pkt[4], &payLen, 2);

    double rcvTow = 123456.25;
    uint16_t week = 2345;
    uint8_t numMeas = 3;
    std::memcpy(&pkt[6 + 0], &rcvTow, 8);
    std::memcpy(&pkt[6 + 8], &week, 2);
    pkt[6 + 11] = numMeas;

    for (int m = 0; m < 3; ++m)
    {
        size_t off = 6 + 16 + static_cast<size_t>(m) * 32;
        double pr = 20000000.0 + m * 100.0;
        std::memcpy(&pkt[off + 0], &pr, 8);
        pkt[off + 20] = 0; // gnssId
        pkt[off + 21] = static_cast<uint8_t>(10 + m); // svId
        pkt[off + 26] = static_cast<uint8_t>(40 + m); // cno
    }
    appendUbxChecksum(pkt);

    int rows = packetSchemaDecoder::countRepeatRows(*rawx, pkt.data(), pkt.size());
    assert(rows == 3);

    decodedRow dr;
    assert(packetSchemaDecoder::decodeRow(*rawx, pkt.data(), pkt.size(), 2, dr));
    assert(std::fabs(dr.values[0].number - 123456.25) < 1e-6);
    auto findCol = [&](const std::string& suffix) -> int
    {
        for (size_t i = 0; i < rawx->columns.size(); ++i)
        {
            const std::string& cn = rawx->columns[i].name;
            if (cn == suffix || (cn.size() > suffix.size() && cn.compare(cn.size() - suffix.size(), suffix.size(), suffix) == 0))
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    int idxRec = findCol("recIdx");
    int idxPr = findCol("prMes");
    assert(idxRec >= 0 && idxPr >= 0);
    assert(dr.values[static_cast<size_t>(idxRec)].number == 2.0);
    assert(std::fabs(dr.values[static_cast<size_t>(idxPr)].number - 20000200.0) < 1e-3);

    // Bounds check test: claim numMeas=50 in a 112-byte payload -> must clamp to 3
    pkt[6 + 11] = 50;
    int clampedRows = packetSchemaDecoder::countRepeatRows(*rawx, pkt.data(), pkt.size());
    assert(clampedRows == 3);

    std::cout << "[PASS] testSchemaAndVarLen\n";
}

static void testMpxDecoders()
{
    // Test SBP default OFF vs explicit ON
    std::vector<uint8_t> sbpPkt = {0x55, 0x0A, 0x02, 0x34, 0x12, 0x02, 0xAA, 0xBB};
    crc16 c16;
    uint16_t crc = c16.calc(&sbpPkt[1], static_cast<uint32_t>(sbpPkt.size() - 1), 0);
    sbpPkt.push_back(static_cast<uint8_t>(crc & 0xff));
    sbpPkt.push_back(static_cast<uint8_t>((crc >> 8) & 0xff));

    mpx decDefault;
    decDefault.init(mpx::defaultMask());
    const uint8_t* raw = nullptr;
    uint16_t len = 0;
    const decoderDescriptor* desc = nullptr;
    int gotDefault = 0;
    for (uint8_t b : sbpPkt)
    {
        if (decDefault.receive(b, &raw, &len, &desc) == 1) gotDefault++;
    }
    assert(gotDefault == 0);

    mpx decWithSbp;
    decWithSbp.init(mpx::defaultMask() | mpx::MASK_SBP);
    int gotSbp = 0;
    for (uint8_t b : sbpPkt)
    {
        if (decWithSbp.receive(b, &raw, &len, &desc) == 1 && desc && desc->id == "SBP") gotSbp++;
    }
    assert(gotSbp == 1);

    std::cout << "[PASS] testMpxDecoders\n";
}

static void testTimeSyncChain()
{
    // Build a 2-hop chain: LOCAL2 -> LOCAL1 -> GPS
    // LOCAL1 = GPS - 1000.0 (offset +1000s to GPS)
    // LOCAL2 = LOCAL1 - 50.0 (offset +50s to LOCAL1)
    std::list<w2r::post_sync_t> s1;
    std::list<w2r::post_sync_t> s2;
    for (int i = 0; i < 20; ++i)
    {
        double gps = 10000.0 + i * 1.0;
        double loc1 = gps - 1000.0;
        double loc2 = loc1 - 50.0;
        s1.push_back({gps, loc1, 2300});
        s2.push_back({loc1, loc2, 1});
    }

    auto m1 = std::make_shared<w2r::post_sync>();
    m1->fit(s1);
    assert(m1->check());

    auto m2 = std::make_shared<w2r::post_sync>();
    m2->fit(s2);
    assert(m2->check());

    timeSyncGraph g;
    timeSyncEdge e1;
    e1.localDomain = "LOCAL1";
    e1.globalDomain = "GPS";
    e1.packetKey = "SYNC1";
    e1.model = m1;
    g.addEdge(e1);

    timeSyncEdge e2;
    e2.localDomain = "LOCAL2";
    e2.globalDomain = "LOCAL1";
    e2.packetKey = "SYNC2";
    e2.model = m2;
    g.addEdge(e2);

    double outGps = 0.0;
    uint16_t wk = 0;
    assert(g.convert("LOCAL2", "GPS", 8955.0, outGps, &wk));
    assert(std::fabs(outGps - 10005.0) < 1e-4);
    assert(wk == 2300);

    std::cout << "[PASS] testTimeSyncChain\n";
}

static void testDecoderHeaderFilter()
{
    const uint32_t kTestBit = (1u << 20);
    decoderDescriptor d;
    d.maskBit = kTestBit;
    d.id = "TEST_HDR";
    d.displayLabel = "TEST_HDR";
    d.defaultEnabled = false;
    d.showInDialog = false;
    d.acceptFileHeader = [](const uint8_t* head, size_t size) -> bool
    {
        return size >= 4 && std::memcmp(head, "MAGC", 4) == 0;
    };
    decoderRegistry::instance().registerDecoder(std::move(d));

    const uint8_t badHead[4] = {'X', 'Y', 'Z', '0'};
    const uint8_t goodHead[4] = {'M', 'A', 'G', 'C'};
    uint32_t mask = mpx::MASK_UBX | kTestBit;
    assert((decoderRegistry::instance().filterMaskForFile(mask, badHead, 4) & kTestBit) == 0);
    assert((decoderRegistry::instance().filterMaskForFile(mask, goodHead, 4) & kTestBit) != 0);

    std::cout << "[PASS] testDecoderHeaderFilter\n";
}

static void testDoNotUseValues()
{
    std::string tmpDef = "test_dnu_def.jsonc";
    {
        std::ofstream ofs(tmpDef);
        ofs << R"({
  "schemaVersion": 1,
  "protocol": "SBF",
  "rawOffset": 0,
  "endian": "little",
  "packets": [
    {
      "name": "SBF-TEST-DNU",
      "classId": 0,
      "packetId": 9999,
      "fields": [
        { "name": "u16val", "offset": 0, "type": "u16", "a": 0.01, "format": "%.2f", "doNotUse": 65535 },
        { "name": "f64val", "offset": 2, "type": "f64", "scale": 57.2957795, "format": "%.6f", "doNotUse": -2e10 },
        { "name": "arrdnu", "offset": 10, "type": "u16", "format": "%u", "doNotUse": ["0xFFFF", "0xFFFE"] }
      ]
    }
  ]
})";
    }

    schemaRegistry reg;
    assert(reg.loadFile(tmpDef));
    const packetDef* def = reg.find("SBF", 0, 9999);
    assert(def != nullptr);

    // Case 1: all Do-Not-Use values -> NaN and empty formatted strings
    uint8_t rawBad[12] = {};
    uint16_t u16Bad = 65535;
    double f64Bad = -2e10;
    uint16_t arrBad = 0xFFFE;
    std::memcpy(&rawBad[0], &u16Bad, 2);
    std::memcpy(&rawBad[2], &f64Bad, 8);
    std::memcpy(&rawBad[10], &arrBad, 2);

    decodedRow drBad;
    assert(packetSchemaDecoder::decodeRow(*def, rawBad, sizeof(rawBad), 0, drBad, true));
    assert(std::isnan(drBad.values[0].number));
    assert(std::isnan(drBad.values[1].number));
    assert(std::isnan(drBad.values[2].number));
    assert(drBad.formatted[0].empty());
    assert(drBad.formatted[1].empty());
    assert(drBad.formatted[2].empty());

    // Case 2: valid values -> properly scaled and formatted
    uint8_t rawOk[12] = {};
    uint16_t u16Ok = 1234;
    double f64Ok = 1.0;
    uint16_t arrOk = 42;
    std::memcpy(&rawOk[0], &u16Ok, 2);
    std::memcpy(&rawOk[2], &f64Ok, 8);
    std::memcpy(&rawOk[10], &arrOk, 2);

    decodedRow drOk;
    assert(packetSchemaDecoder::decodeRow(*def, rawOk, sizeof(rawOk), 0, drOk, true));
    assert(std::fabs(drOk.values[0].number - 12.34) < 1e-9);
    assert(drOk.formatted[0] == "12.34");
    assert(std::fabs(drOk.values[1].number - 57.2957795) < 1e-6);
    assert(drOk.values[2].number == 42.0);
    assert(drOk.formatted[2] == "42");

    std::error_code ec;
    std::filesystem::remove(tmpDef, ec);
    std::cout << "[PASS] testDoNotUseValues\n";
}

static void testW2PostProcessRoundTrip()
{
    schemaRegistry reg;
    std::vector<std::string> warnings;
    assert(reg.loadFile("definitions/w2r.jsonc", &warnings));

    std::filesystem::path tmpW2 = std::filesystem::temp_directory_path() / "test_post_roundtrip.w2";
    {
        std::ofstream ofs(tmpW2, std::ios::binary);
        assert(ofs.is_open());

        // W2R-POST-POSCMP
        w2post::w2NavCmpPacket posPkt{};
        posPkt.global = 100.5;
        posPkt.enu0[0] = 1.0; posPkt.enu0[1] = 2.0; posPkt.enu0[2] = 3.0;
        posPkt.enu1[0] = 1.5; posPkt.enu1[1] = 2.25; posPkt.enu1[2] = 3.1;
        posPkt.flags = 0;
        w2post::writeW2Packet(ofs, posPkt, w2post::kClassPost, w2post::kIdPostPosCmp);

        // W2R-POST-POSERR
        w2post::w2GnssErrStatPacket posErr{};
        posErr.stat.rmse[0] = 0.5;
        posErr.stat.rmse[3] = 0.559;
        w2post::writeW2Packet(ofs, posErr, w2post::kClassPost, w2post::kIdPostPosErr);

        // W2R-POST-RPYCMP
        w2post::w2RpyCmpPacket rpyPkt{};
        rpyPkt.global = 100.5;
        rpyPkt.rpy0[2] = static_cast<float>(90.0 * w2post::kDeg2Rad);
        rpyPkt.rpy1[2] = static_cast<float>(91.5 * w2post::kDeg2Rad);
        rpyPkt.yaw01 = static_cast<float>(1.5 * w2post::kDeg2Rad);
        rpyPkt.delta = static_cast<float>(1.5 * w2post::kDeg2Rad);
        w2post::writeW2Packet(ofs, rpyPkt, w2post::kClassPost, w2post::kIdPostRpyCmp);

        // W2R-POST-RPYERR
        w2post::w2InsErrStatPacket rpyErr{};
        rpyErr.stat.rmse[2] = 1.5 * w2post::kDeg2Rad;
        w2post::writeW2Packet(ofs, rpyErr, w2post::kClassPost, w2post::kIdPostInsRpyErr);

        // W2R-POST-CORIMUR0
        w2post::w2ImuPacket imuPkt{};
        imuPkt.global = 100.5;
        imuPkt.local = 10.5;
        imuPkt.temp[0] = 25.5f;
        imuPkt.temp[1] = 25.5f;
        imuPkt.gyro[0] = 1.25; imuPkt.gyro[1] = -0.5; imuPkt.gyro[2] = 0.1;
        imuPkt.acel[0] = 0.01; imuPkt.acel[1] = -0.02; imuPkt.acel[2] = 1.0;
        imuPkt.flags = w2post::kW2ImuFlagHasGlobal | w2post::kW2ImuFlagHasLocal | w2post::kW2ImuFlagHasTemp;
        w2post::writeW2Packet(ofs, imuPkt, w2post::kClassPost, w2post::kIdCorImuRate);

        // W2R-POST-INS-PVAT
        w2post::w2InsPvatPacket pvatPkt{};
        pvatPkt.time = 100.5;
        pvatPkt.x[0] = 35.68 * w2post::kDeg2Rad;
        pvatPkt.x[1] = 139.76 * w2post::kDeg2Rad;
        pvatPkt.x[2] = 45.0;
        pvatPkt.x[3] = 1.0; pvatPkt.x[4] = 2.0; pvatPkt.x[5] = -0.5;
        pvatPkt.x[6] = 1.0 * w2post::kDeg2Rad;
        pvatPkt.x[7] = -2.0 * w2post::kDeg2Rad;
        pvatPkt.x[8] = 45.0 * w2post::kDeg2Rad;
        w2post::writeW2Packet(ofs, pvatPkt, w2post::kClassPost, w2post::kIdPostInsPvat);

        // W2R-POST-NOTES and W2R-POST-LOG
        w2post::writeW2NotesAndLogs(ofs, "Test Notes", {"Line 1", "Line 2"});
        ofs.close();
    }

    logDecoder dec(reg);
    auto log = dec.decodeFile(tmpW2.string(), mpx::defaultMask());
    assert(log != nullptr);

    auto checkStream = [&](const std::string& key, size_t expectedCount)
    {
        auto it = log->streams().find(key);
        assert(it != log->streams().end());
        assert(it->second != nullptr);
        assert(it->second->schema != nullptr);
        assert(it->second->entries.size() == expectedCount);
        return it->second;
    };

    auto stPos = checkStream("W2R/0/W2R-POST-POSCMP", 1);
    checkStream("W2R/0/W2R-POST-POSERR", 1);
    auto stRpy = checkStream("W2R/0/W2R-POST-RPYCMP", 1);
    checkStream("W2R/0/W2R-POST-RPYERR", 1);
    auto stImu = checkStream("W2R/0/W2R-POST-CORIMUR0", 1);
    auto stPvat = checkStream("W2R/0/W2R-POST-INS-PVAT", 1);
    auto stNotes = checkStream("W2R/0/W2R-POST-NOTES", 1);
    auto stLog = checkStream("W2R/0/W2R-POST-LOG", 2);

    // Verify decoded values
    decodedRow dr;
    const uint8_t* fbuf = log->file().data();
    assert(packetSchemaDecoder::decodeRow(*stPos->schema, fbuf + stPos->entries[0].fileOffset, stPos->entries[0].length, 0, dr, false));
    assert(std::fabs(dr.values[0].number - 100.5) < 1e-6);

    assert(packetSchemaDecoder::decodeRow(*stRpy->schema, fbuf + stRpy->entries[0].fileOffset, stRpy->entries[0].length, 0, dr, false));
    assert(std::fabs(dr.values[7].number - 1.5) < 1e-3); // yawerr in deg

    assert(packetSchemaDecoder::decodeRow(*stImu->schema, fbuf + stImu->entries[0].fileOffset, stImu->entries[0].length, 0, dr, false));
    assert(std::fabs(dr.values[4].number - 1.25) < 1e-6); // wx in deg/s
    assert(std::fabs(dr.values[9].number - 1.0) < 1e-6);  // az in G

    assert(packetSchemaDecoder::decodeRow(*stPvat->schema, fbuf + stPvat->entries[0].fileOffset, stPvat->entries[0].length, 0, dr, false));
    assert(std::fabs(dr.values[1].number - 35.68) < 1e-6);  // latitude in deg
    assert(std::fabs(dr.values[2].number - 139.76) < 1e-6); // longitude in deg

    assert(packetSchemaDecoder::decodeRow(*stNotes->schema, fbuf + stNotes->entries[0].fileOffset, stNotes->entries[0].length, 0, dr, true));
    assert(dr.formatted[0] == "Test Notes");

    assert(packetSchemaDecoder::decodeRow(*stLog->schema, fbuf + stLog->entries[1].fileOffset, stLog->entries[1].length, 0, dr, true));
    assert(dr.formatted[0] == "Line 2");

    std::error_code ec;
    std::filesystem::remove(tmpW2, ec);
    std::cout << "[PASS] testW2PostProcessRoundTrip\n";
}

int main()
{
    testExpressions();
    testSchemaAndVarLen();
    testMpxDecoders();
    testTimeSyncChain();
    testDecoderHeaderFilter();
    testDoNotUseValues();
    testW2PostProcessRoundTrip();
    std::cout << "ALL CORE TESTS PASSED!\n";
    return 0;
}

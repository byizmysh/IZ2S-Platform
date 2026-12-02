#include <cassert>
#include <cstdint>
#include <cstring>
#include <fstream>
#include "../source/iz2s_boot_mode.hpp"

int main(int argc, char** argv) {
    assert(iz2sSelectReceiptSource(false, false) == Iz2sReceiptSource::Override);
    assert(iz2sSelectReceiptSource(true, true) == Iz2sReceiptSource::Defaults);
    assert(iz2sSelectReceiptSource(true, false) == Iz2sReceiptSource::Reject);
    assert(iz2sSelectReceiptSource(false, true) == Iz2sReceiptSource::Reject);
    assert(iz2sParseBootMode(nullptr, 0) == Iz2sBootMode::Iz2s);
    assert(iz2sParseBootMode("", 0) == Iz2sBootMode::Iz2s);
    assert(iz2sParseBootMode("iz2s\n", 5) == Iz2sBootMode::Iz2s);
    assert(iz2sParseBootMode("dual\n", 5) == Iz2sBootMode::Dual);
    assert(iz2sParseBootMode("kaihen-frontend\n", 16) == Iz2sBootMode::Kaihen);
    assert(iz2sParseBootMode("dual\nextra", 10) == Iz2sBootMode::Iz2s);
    assert(iz2sParseBootMode("dual\r\n", 6) == Iz2sBootMode::Iz2s);
    assert(!iz2sUseKaihenLoader(Iz2sBootMode::Iz2s, true));
    assert(!iz2sArmsLaunch(Iz2sBootMode::Iz2s, true));
    assert(iz2sArmsLaunch(Iz2sBootMode::Dual, true));
    assert(!iz2sArmsLaunch(Iz2sBootMode::Kaihen, true));
    assert(!iz2sUseKaihenLoader(Iz2sBootMode::Dual, false));
    assert(iz2sUseKaihenLoader(Iz2sBootMode::Dual, true));
    assert(!iz2sUseKaihenLoader(Iz2sBootMode::Dual, false, true));
    assert(iz2sUseKaihenLoader(Iz2sBootMode::Kaihen, false));
    assert(!iz2sUseKaihenLoader(Iz2sBootMode::Kaihen, false, true));

    const char pin[] =
        "b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e\n";
    const char compatibility[] =
        "protocol=14 sha256=b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e\n";
    static_assert(sizeof(pin) - 1 == 65);
    static_assert(sizeof(compatibility) - 1 == 84);
    uint8_t expected[32] = {}, received[32] = {};
    uint32_t protocol = 0;
    assert(iz2sParseSha256Pin(pin, sizeof(pin) - 1, expected));
    assert(iz2sParseCompatReceipt(compatibility, sizeof(compatibility) - 1,
                                   &protocol, received));
    assert(protocol == 14 && !std::memcmp(expected, received, 32));
    char broken[sizeof(compatibility)];
    std::memcpy(broken, compatibility, sizeof(broken));
    broken[9] = 'x';
    assert(!iz2sParseCompatReceipt(broken, sizeof(broken) - 1,
                                    &protocol, received));
    std::memcpy(broken, compatibility, sizeof(broken));
    broken[20] = 'B';
    assert(!iz2sParseCompatReceipt(broken, sizeof(broken) - 1,
                                    &protocol, received));

    uint8_t nso[0x100] = {};
    std::memcpy(nso, "NSO0", 4);
    auto word = [&](size_t offset, uint32_t value) {
        std::memcpy(nso + offset, &value, sizeof(value));
    };
    word(0x0c, 7);
    for (size_t i = 0; i < 3; i++) {
        word(0x10 + i * 0x10, static_cast<uint32_t>(0x100 + i * 0x100));
        word(0x60 + i * 4, 0x100);
    }
    assert(iz2sValidNsoHeader(nso, 0x400));
    assert(!iz2sValidNsoHeader(nso, 0x3ff));
    word(0x20, 0x180);
    assert(!iz2sValidNsoHeader(nso, 0x400));
    word(0x20, 0x200);
    nso[0] = 0;
    assert(!iz2sValidNsoHeader(nso, 0x400));
    if (argc == 2) {
        std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
        assert(file);
        const auto size = file.tellg();
        assert(size >= 0x100);
        file.seekg(0);
        uint8_t published[0x100] = {};
        file.read(reinterpret_cast<char*>(published), sizeof(published));
        assert(file && iz2sValidNsoHeader(published, static_cast<uint64_t>(size)));
    }
}

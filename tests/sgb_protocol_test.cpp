#include "sgb_protocol.h"
#include "../platform/sdl/include/typedefs.h"
#include "../platform/ds/include/common.h"

#include <assert.h>
#include <stddef.h>

int main() {
    static_assert(offsetof(SharedData, sgbHostPcm) % 4 == 0, "unaligned PCM");
    static_assert(sizeof(SharedData::sgbHostPcm[0]) % 4 == 0, "unaligned stride");
    for (unsigned buffer = 0; buffer < 2; ++buffer) {
        const u32 payload = gbSoundCommand(GBSND_SGB_BUFFER_COMMAND, buffer);
        assert((payload >> 20) == GBSND_SGB_BUFFER_COMMAND);
        assert((payload & 0xffff) == buffer);
    }

    sgb_protocol::PacketHeader header = sgb_protocol::decodeHeader(0);
    assert(!header.valid && header.command == 0 && header.packetCount == 0);
    for (unsigned command = 0; command < 32; ++command) {
        for (unsigned count = 1; count <= 7; ++count) {
            header = sgb_protocol::decodeHeader((uint8_t)((command << 3) | count));
            assert(header.valid);
            assert(header.command == command);
            assert(header.packetCount == count);
        }
        assert(sgb_protocol::isImplementedCommand((uint8_t)command) ==
                (command <= 0x19));
    }
    assert(sgb_protocol::boundedDataSndLength(0) == 0);
    assert(sgb_protocol::boundedDataSndLength(11) == 11);
    assert(sgb_protocol::boundedDataSndLength(12) == 11);
    assert(sgb_protocol::boundedDataSndLength(255) == 11);
    return 0;
}

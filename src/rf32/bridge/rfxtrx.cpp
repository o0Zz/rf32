#include "rf32/bridge/rfxtrx.h"

#include <string.h>

#include "rf32/platform/system.h"
#include "rf32/protocols/somfy_rts.h"

namespace rf32 {
namespace bridge {

namespace {

// Receiving mode bit of a protocol in the 4 mode bytes (status bytes 7..10). A protocol without
// a mode bit is always reported.
struct ModeBit {
    ProtocolId id;
    uint8_t byte;
    uint8_t bit;
};

constexpr ModeBit kModeBits[] = {
    {ProtocolId::Pt2262, 0, 3},     // Lighting4
    {ProtocolId::Arc, 2, 1},        // ARC
    {ProtocolId::ChaconDio, 2, 2},  // AC
    {ProtocolId::Oregon, 2, 5},     // Oregon Scientific
};

const ModeBit *modeBit(ProtocolId id) {
    for (const ModeBit &mode : kModeBits) {
        if (mode.id == id) {
            return &mode;
        }
    }
    return nullptr;
}

// Sensor subtypes per rf32 protocol. They keep two protocols with the same id apart in the host;
// the RFXCOM model name the host shows for them is only a label.
struct SensorSubtypes {
    ProtocolId id;
    uint8_t temperature;  // 0x50
    uint8_t tempHumidity; // 0x52
    uint8_t rain;         // 0x55
    uint8_t wind;         // 0x56
};

constexpr SensorSubtypes kSensorSubtypes[] = {
    {ProtocolId::Oregon, 0x02, 0x01, 0x01, 0x02},
    {ProtocolId::DigooR8h, 0x0B, 0x07, 0x03, 0x04},
    {ProtocolId::Rs8706w, 0x0A, 0x08, 0x03, 0x04},
};

const SensorSubtypes *sensorSubtypes(ProtocolId id) {
    for (const SensorSubtypes &subtypes : kSensorSubtypes) {
        if (subtypes.id == id) {
            return &subtypes;
        }
    }
    return nullptr;
}

// Signal byte of the received packets: battery level in the low nibble (0 = low .. 9 = full),
// signal level in the high nibble (0..15).
uint8_t signalByte(const Message &message, bool battery) {
    uint8_t level = 0;
    if (message.has(field::kRssi)) {
        const int value = (message.rssiDbm + 120) / 5;  // About -120 dBm .. -45 dBm
        level = static_cast<uint8_t>(value < 0 ? 0 : value > 15 ? 15 : value);
    }
    uint8_t low = 0;
    if (battery) {
        low = message.has(field::kBattery) && message.batteryLow ? 0 : 9;
    }
    return static_cast<uint8_t>(level << 4 | low);
}

// Tenths, rounded, absolute value.
uint32_t tenths(float value) {
    if (value < 0) {
        value = -value;
    }
    return static_cast<uint32_t>(value * 10.0f + 0.5f);
}

// Temperature in tenths of a degree, sign in bit 15.
void putTemperature(uint8_t *out, float celsius) {
    uint32_t value = tenths(celsius);
    if (value > 0x7FFF) {
        value = 0x7FFF;
    }
    out[0] = static_cast<uint8_t>((value >> 8) | (celsius < 0 ? 0x80 : 0));
    out[1] = static_cast<uint8_t>(value);
}

// Humidity status: normal, comfortable, dry, wet.
uint8_t humidityStatus(float humidity) {
    if (humidity < 30.0f) {
        return 0x02;
    }
    if (humidity > 70.0f) {
        return 0x03;
    }
    return humidity >= 40.0f && humidity <= 60.0f ? 0x01 : 0x00;
}

// RFY commands
constexpr uint8_t kRfyStop = 0x00;
constexpr uint8_t kRfyUp = 0x01;
constexpr uint8_t kRfyDown = 0x03;
constexpr uint8_t kRfyProgram = 0x07;

size_t encodeSomfy(const Message &message, uint8_t *p) {
    uint8_t command;
    switch (static_cast<protocols::SomfyButton>(protocols::SomfyRts::buttonFor(message))) {
    case protocols::SomfyButton::My: command = kRfyStop; break;
    case protocols::SomfyButton::Up: command = kRfyUp; break;
    case protocols::SomfyButton::Down: command = kRfyDown; break;
    case protocols::SomfyButton::Prog: command = kRfyProgram; break;
    default: return 0;  // No RFY command for the other buttons
    }
    const uint32_t id = (message.address >> 4) & 0xFFFFF;
    const uint8_t packet[] = {0x0C, Rfxtrx::kRfy, 0x00, 0,
                              static_cast<uint8_t>(id >> 16), static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id),
                              static_cast<uint8_t>(message.address & 0x0F), command, 0, 0, 0,
                              signalByte(message, false)};
    memcpy(p, packet, sizeof(packet));
    return sizeof(packet);
}

size_t encodeSensor(const Message &message, uint8_t *p) {
    const SensorSubtypes *subtypes = sensorSubtypes(message.protocol);
    if (!subtypes) {
        return 0;
    }
    const uint16_t id = static_cast<uint16_t>((message.address & 0xFF) << 8 | message.unit);
    p[4] = static_cast<uint8_t>(id >> 8);
    p[5] = static_cast<uint8_t>(id);
    const bool temperature = message.has(field::kTemperature);

    if (message.has(field::kWind)) {
        p[0] = 0x10;
        p[1] = Rfxtrx::kWind;
        p[2] = subtypes->wind;
        p[6] = static_cast<uint8_t>(message.windDirection >> 8);
        p[7] = static_cast<uint8_t>(message.windDirection);
        const uint32_t speed = tenths(message.windSpeed);
        const uint32_t gust = tenths(message.windGust);
        p[8] = static_cast<uint8_t>(speed >> 8);
        p[9] = static_cast<uint8_t>(speed);
        p[10] = static_cast<uint8_t>(gust >> 8);
        p[11] = static_cast<uint8_t>(gust);
        memset(&p[12], 0, 4);  // Temperature and chill: only for the TFA subtype
        p[16] = signalByte(message, true);
        return 17;
    }
    if (message.has(field::kRain) && temperature) {
        p[0] = 0x0A;
        p[1] = Rfxtrx::kTempRain;
        p[2] = 0x01;
        putTemperature(&p[6], message.temperature);
        uint32_t rain = tenths(message.rainMm);
        if (rain > 0x7FFF) {
            rain = 0x7FFF;
        }
        p[8] = static_cast<uint8_t>(rain >> 8);
        p[9] = static_cast<uint8_t>(rain);
        p[10] = signalByte(message, true);
        return 11;
    }
    if (message.has(field::kRain)) {
        p[0] = 0x0B;
        p[1] = Rfxtrx::kRain;
        p[2] = subtypes->rain;
        p[6] = 0;  // Rain rate: not measured
        p[7] = 0;
        const uint32_t rain = tenths(message.rainMm);
        p[8] = static_cast<uint8_t>(rain >> 16);
        p[9] = static_cast<uint8_t>(rain >> 8);
        p[10] = static_cast<uint8_t>(rain);
        p[11] = signalByte(message, true);
        return 12;
    }
    if (temperature && message.has(field::kHumidity)) {
        p[0] = 0x0A;
        p[1] = Rfxtrx::kTempHumidity;
        p[2] = subtypes->tempHumidity;
        putTemperature(&p[6], message.temperature);
        const float humidity = message.humidity < 0 ? 0 : message.humidity > 100 ? 100 : message.humidity;
        p[8] = static_cast<uint8_t>(humidity + 0.5f);
        p[9] = humidityStatus(humidity);
        p[10] = signalByte(message, true);
        return 11;
    }
    if (temperature) {
        p[0] = 0x08;
        p[1] = Rfxtrx::kTemperature;
        p[2] = subtypes->temperature;
        putTemperature(&p[6], message.temperature);
        p[8] = signalByte(message, true);
        return 9;
    }
    return 0;
}

}  // namespace

Rfxtrx::Rfxtrx(Hub &hub, Write write, void *context) : hub_(hub), write_(write), context_(context) {}

size_t Rfxtrx::encode(const Message &message, uint8_t sequence, uint8_t *packet, size_t size) {
    uint8_t p[kMaxPacket] = {};
    size_t length = 0;
    switch (message.protocol) {
    case ProtocolId::Arc:
        if (message.address > 15 || message.unit < 1 || message.unit > 16 ||
            (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        p[0] = 0x07;
        p[1] = kLighting1;
        p[2] = 0x01;  // ARC
        p[4] = static_cast<uint8_t>('A' + message.address);
        p[5] = message.unit;
        p[6] = message.command == Command::On ? 0x01 : 0x00;
        p[7] = signalByte(message, false);
        length = 8;
        break;
    case ProtocolId::ChaconDio: {
        if (message.unit > 15 || (message.command != Command::On && message.command != Command::Off)) {
            return 0;
        }
        const bool on = message.command == Command::On;
        const bool group = message.has(field::kGroup) && message.group;
        const uint32_t id = message.address & 0x3FFFFFF;
        p[0] = 0x0B;
        p[1] = kLighting2;
        p[2] = 0x00;  // AC
        p[4] = static_cast<uint8_t>(id >> 24);
        p[5] = static_cast<uint8_t>(id >> 16);
        p[6] = static_cast<uint8_t>(id >> 8);
        p[7] = static_cast<uint8_t>(id);
        p[8] = static_cast<uint8_t>(message.unit + 1);
        p[9] = group ? (on ? 0x04 : 0x03) : (on ? 0x01 : 0x00);
        p[10] = 0;  // Dim level
        p[11] = signalByte(message, false);
        length = 12;
        break;
    }
    case ProtocolId::Pt2262: {
        const uint32_t code = (message.address << 4 | (message.rawCommand & 0x0F)) & 0xFFFFFF;
        const uint16_t pulse = message.has(field::kPulse) ? message.pulseUs : 0;
        p[0] = 0x09;
        p[1] = kLighting4;
        p[2] = 0x00;  // PT2262
        p[4] = static_cast<uint8_t>(code >> 16);
        p[5] = static_cast<uint8_t>(code >> 8);
        p[6] = static_cast<uint8_t>(code);
        p[7] = static_cast<uint8_t>(pulse >> 8);
        p[8] = static_cast<uint8_t>(pulse);
        p[9] = signalByte(message, false);
        length = 10;
        break;
    }
    case ProtocolId::SomfyRts:
        length = encodeSomfy(message, p);
        break;
    default:
        length = encodeSensor(message, p);
        break;
    }
    if (length == 0 || length > size) {
        return 0;
    }
    p[3] = sequence;
    memcpy(packet, p, length);
    return length;
}

Result Rfxtrx::decode(const uint8_t *p, size_t size, Message &message) {
    if (size < 4 || p[0] + 1u != size) {
        return kInvalidData;
    }
    message = Message();
    const uint8_t type = p[1];
    const uint8_t subtype = p[2];

    if (type == kLighting1) {
        if (size < 8) {
            return kInvalidData;
        }
        if (subtype != 0x01 || p[4] < 'A' || p[4] > 'P' || p[5] < 1 || p[5] > 16 || p[6] > 0x01) {
            return kNotSupported;  // Only ARC on / off
        }
        message.protocol = ProtocolId::Arc;
        message.address = static_cast<uint32_t>(p[4] - 'A');
        message.unit = p[5];
        message.command = p[6] == 0x01 ? Command::On : Command::Off;
        return kSuccess;
    }
    if (type == kLighting2) {
        if (size < 12) {
            return kInvalidData;
        }
        const uint8_t command = p[9];
        if (subtype != 0x00 || p[4] > 0x03 || p[8] < 1 || p[8] > 16 ||
            (command != 0x00 && command != 0x01 && command != 0x03 && command != 0x04)) {
            return kNotSupported;  // Only AC on / off / group on / group off, no dimming
        }
        message.protocol = ProtocolId::ChaconDio;
        message.address = static_cast<uint32_t>(p[4]) << 24 | static_cast<uint32_t>(p[5]) << 16 |
                          static_cast<uint32_t>(p[6]) << 8 | p[7];
        message.unit = static_cast<uint8_t>(p[8] - 1);
        message.command = command == 0x01 || command == 0x04 ? Command::On : Command::Off;
        if (command >= 0x03) {
            message.unit = 0;
            message.setGroup(true);
        }
        return kSuccess;
    }
    if (type == kLighting4) {
        if (size < 10) {
            return kInvalidData;
        }
        if (subtype != 0x00) {
            return kNotSupported;
        }
        const uint32_t code = static_cast<uint32_t>(p[4]) << 16 | static_cast<uint32_t>(p[5]) << 8 | p[6];
        const uint16_t pulse = static_cast<uint16_t>(p[7] << 8 | p[8]);
        message.protocol = ProtocolId::Pt2262;
        message.address = code >> 4;
        message.command = Command::Raw;
        message.rawCommand = static_cast<uint8_t>(code & 0x0F);
        if (pulse != 0) {
            message.setPulse(pulse);
        }
        return kSuccess;
    }
    if (type == kRfy) {
        if (size < 9) {
            return kInvalidData;
        }
        if ((subtype != 0x00 && subtype != 0x01) || p[4] > 0x0F || p[7] > 0x0F) {
            return kNotSupported;  // RFY and RFY extended, 20-bit id, unit 0..15
        }
        switch (p[8]) {
        case kRfyStop: message.command = Command::Stop; break;
        case kRfyUp: message.command = Command::Up; break;
        case kRfyDown: message.command = Command::Down; break;
        case kRfyProgram: message.command = Command::Prog; break;
        default: return kNotSupported;
        }
        message.protocol = ProtocolId::SomfyRts;
        const uint32_t id = static_cast<uint32_t>(p[4]) << 16 | static_cast<uint32_t>(p[5]) << 8 | p[6];
        message.address = id << 4 | p[7];
        return kSuccess;  // rollingCode 0: the protocol takes the next one
    }
    return kNotSupported;
}

void Rfxtrx::receive(const uint8_t *data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        const uint32_t now = time_now_ms();
        if (length_ > 0 && now - lastByteMs_ > kPacketTimeoutMs) {
            length_ = 0;  // Incomplete packet: start again
        }
        lastByteMs_ = now;
        if (length_ == 0 && data[i] == 0) {
            continue;  // Empty packet
        }
        if (length_ < kMaxPacket) {
            buffer_[length_] = data[i];
        }
        ++length_;
        if (length_ == static_cast<size_t>(buffer_[0]) + 1) {
            const size_t packetSize = length_;
            length_ = 0;
            if (packetSize <= kMaxPacket) {
                handle(buffer_, packetSize);
            }  // else: too long for rf32, dropped
        }
    }
}

void Rfxtrx::handle(const uint8_t *packet, size_t size) {
    if (size < 5) {
        return;
    }
    if (packet[1] == kInterfaceControl) {
        interfaceCommand(packet);
        return;
    }
    Message message;
    Result ret = decode(packet, size, message);
    if (ret == kSuccess) {
        ret = hub_.send(message);
    }
    if (ret != kSuccess) {
        RF32_LOG_WARNING("rfxtrx: command 0x%02X/0x%02X not sent (%d)", packet[1], packet[2], ret);
    }
    uint8_t result = kNak;
    if (ret == kSuccess) {
        result = kAck;
    }
    const uint8_t answer[] = {0x04, kTransmitterMessage, 0x01, packet[3], result};
    send(answer, sizeof(answer));
}

void Rfxtrx::interfaceCommand(const uint8_t *packet) {
    const uint8_t sequence = packet[3];
    const uint8_t command = packet[4];
    switch (command) {
    case kReset:
        started_ = false;  // No answer: the host waits, then flushes what it received
        break;
    case kGetStatus:
        sendStatus(sequence, command);
        break;
    case kSetMode:
        if (packet[0] >= 0x0D) {
            uint8_t supported[kModeBytes];
            supportedModes(supported);
            for (uint8_t i = 0; i < kModeBytes; ++i) {
                modes_[i] = packet[7 + i] & supported[i];
            }
            modesSet_ = true;
        }
        sendStatus(sequence, command);
        break;
    case kSave:
        sendStatus(sequence, command);
        break;
    case kStartReceiver: {
        started_ = true;
        uint8_t answer[21] = {0x14, kInterfaceMessage, kStartReceiver, sequence, kStartReceiver};
        memcpy(&answer[5], "Copyright RFXCOM", 16);  // Expected by the hosts
        send(answer, sizeof(answer));
        break;
    }
    default: {
        const uint8_t answer[] = {0x04, kInterfaceMessage, 0xFF, sequence, command};  // Wrong command
        send(answer, sizeof(answer));
        break;
    }
    }
}

void Rfxtrx::supportedModes(uint8_t (&modes)[kModeBytes]) const {
    memset(modes, 0, sizeof(modes));
    for (const ModeBit &mode : kModeBits) {
        if (hub_.supports(mode.id)) {
            modes[mode.byte] |= static_cast<uint8_t>(1u << mode.bit);
        }
    }
}

bool Rfxtrx::enabled(ProtocolId id) const {
    const ModeBit *mode = modeBit(id);
    return !mode || !modesSet_ || (modes_[mode->byte] & (1u << mode->bit)) != 0;
}

void Rfxtrx::sendStatus(uint8_t sequence, uint8_t command) {
    uint8_t modes[kModeBytes];
    if (modesSet_) {
        memcpy(modes, modes_, sizeof(modes));
    } else {
        supportedModes(modes);
    }
    const uint8_t status[21] = {0x14, kInterfaceMessage, 0x00, sequence, command,
                                kTransceiverType, kFirmwareVersion, modes[0], modes[1], modes[2], modes[3],
                                1, 0,  // Hardware version
                                0,     // Output power
                                kFirmwareType};
    send(status, sizeof(status));
}

void Rfxtrx::onMessage(const Message &message) {
    if (!started_ || !enabled(message.protocol)) {
        return;
    }
    uint8_t packet[kMaxPacket];
    const size_t size = encode(message, sequence_, packet, sizeof(packet));
    if (size > 0) {
        ++sequence_;
        send(packet, size);
    }
}

void Rfxtrx::send(const uint8_t *packet, size_t size) {
    if (write_) {
        write_(packet, size, context_);
    }
}

}  // namespace bridge
}  // namespace rf32

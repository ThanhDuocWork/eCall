#include "OtaCodec.h"

#include <sstream>

namespace ota
{
namespace
{
constexpr uint16_t kCrcPolynomial = 0x1021;
constexpr uint16_t kCrcTopBit = 0x8000;
constexpr int kBitsPerByte = 8;
constexpr uint16_t kByteMask = 0xFF;
constexpr size_t kHeaderSize = 2;
constexpr size_t kCmdLenSize = 3;
constexpr size_t kCrcSize = 2;
constexpr size_t kMaxFieldLength = 0xFF;
constexpr size_t kLengthPrefixSize = 1;
constexpr size_t kStatusStateIndex = 0;
constexpr size_t kStatusProgressIndex = 1;
constexpr size_t kStatusErrIndex = 2;
constexpr size_t kStatusVersionLenIndex = 3;
constexpr size_t kStatusVersionIndex = 4;
constexpr uint8_t kPrintableFirst = 0x20;
constexpr uint8_t kPrintableLast = 0x7E;
constexpr char kUnprintableReplacement = '?';

void append_length_prefixed(const std::string& field, std::vector<uint8_t>& out)
{
    out.push_back(static_cast<uint8_t>(field.size()));
    out.insert(out.end(), field.begin(), field.end());
}

uint8_t low_byte(uint16_t value)
{
    return static_cast<uint8_t>(value & kByteMask);
}

uint8_t high_byte(uint16_t value)
{
    return static_cast<uint8_t>((value >> kBitsPerByte) & kByteMask);
}

uint16_t with_high_byte(uint16_t low, uint8_t high)
{
    return static_cast<uint16_t>(low | (static_cast<uint16_t>(high) << kBitsPerByte));
}

std::string parse_status_role(const std::vector<uint8_t>& payload, size_t role_len_index)
{
    if (payload.size() <= role_len_index)
    {
        return std::string();
    }
    const size_t role_len = payload[role_len_index];
    const size_t role_begin = role_len_index + kLengthPrefixSize;
    if (payload.size() < role_begin + role_len)
    {
        return std::string();
    }
    return to_printable_ascii(payload.begin() + role_begin, payload.begin() + role_begin + role_len);
}
}

uint16_t crc16_ccitt_false(const uint8_t* data, size_t len, uint16_t crc)
{
    for (size_t i = 0; i < len; ++i)
    {
        crc ^= static_cast<uint16_t>(data[i]) << kBitsPerByte;
        for (int bit = 0; bit < kBitsPerByte; ++bit)
        {
            if (crc & kCrcTopBit)
            {
                crc = static_cast<uint16_t>((crc << 1) ^ kCrcPolynomial);
            }
            else
            {
                crc = static_cast<uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

bool encode_frame(uint8_t cmd, const std::vector<uint8_t>& payload, std::vector<uint8_t>& out)
{
    if (payload.size() > kFrameMaxPayload)
    {
        return false;
    }
    const uint16_t len = static_cast<uint16_t>(payload.size());
    out.clear();
    out.reserve(kFrameOverhead + payload.size());
    out.push_back(kFrameHeader0);
    out.push_back(kFrameHeader1);
    out.push_back(cmd);
    out.push_back(low_byte(len));
    out.push_back(high_byte(len));
    out.insert(out.end(), payload.begin(), payload.end());
    const uint16_t crc = crc16_ccitt_false(out.data() + kHeaderSize, out.size() - kHeaderSize);
    out.push_back(low_byte(crc));
    out.push_back(high_byte(crc));
    return true;
}

bool build_ota_trigger_payload(const std::string& version, const std::string& url, std::vector<uint8_t>& out)
{
    if (version.empty() || version.size() > kMaxFieldLength || url.size() > kMaxFieldLength)
    {
        return false;
    }
    out.clear();
    out.reserve(2 * kLengthPrefixSize + version.size() + url.size());
    append_length_prefixed(version, out);
    append_length_prefixed(url, out);
    return out.size() <= kFrameMaxPayload;
}

bool build_ota_confirm_payload(const std::string& version, std::vector<uint8_t>& out)
{
    if (version.empty() || version.size() > kMaxFieldLength)
    {
        return false;
    }
    out.clear();
    out.reserve(kLengthPrefixSize + version.size());
    append_length_prefixed(version, out);
    return true;
}

bool parse_mcu_status(const std::vector<uint8_t>& payload, McuStatus& out)
{
    if (payload.size() < kStatusVersionIndex)
    {
        return false;
    }
    const size_t version_end = kStatusVersionIndex + payload[kStatusVersionLenIndex];
    if (payload.size() < version_end)
    {
        return false;
    }
    out.state = payload[kStatusStateIndex];
    out.progress = payload[kStatusProgressIndex];
    out.err = payload[kStatusErrIndex];
    out.version = to_printable_ascii(payload.begin() + kStatusVersionIndex, payload.begin() + version_end);
    out.role = parse_status_role(payload, version_end);
    return true;
}

std::string to_printable_ascii(std::vector<uint8_t>::const_iterator begin, std::vector<uint8_t>::const_iterator end)
{
    std::string out;
    for (std::vector<uint8_t>::const_iterator it = begin; it != end; ++it)
    {
        const uint8_t c = *it;
        out.push_back((c >= kPrintableFirst && c <= kPrintableLast) ? static_cast<char>(c) : kUnprintableReplacement);
    }
    return out;
}

std::vector<uint8_t> build_nack_payload(uint8_t cmd, uint8_t reason)
{
    std::vector<uint8_t> out;
    out.push_back(cmd);
    out.push_back(reason);
    return out;
}

std::string format_mcu_status(const McuStatus& status)
{
    std::ostringstream oss;
    oss << "state=" << state_to_string(status.state) << "(" << static_cast<unsigned>(status.state) << ")"
        << " progress=" << static_cast<unsigned>(status.progress) << "%"
        << " err=" << err_to_string(status.err) << "(" << static_cast<unsigned>(status.err) << ")"
        << " version=" << (status.version.empty() ? std::string("<empty>") : status.version)
        << " role=" << (status.role.empty() ? std::string("<none>") : status.role);
    return oss.str();
}

FrameParser::FrameParser()
    : state_(State::WAIT_HEADER_0), cmd_(0), len_(0), rx_crc_(0), last_error_cmd_(0), last_byte_ms_(0)
{
}

uint8_t FrameParser::last_error_cmd() const
{
    return last_error_cmd_;
}

void FrameParser::reset_frame()
{
    state_ = State::WAIT_HEADER_0;
    cmd_ = 0;
    len_ = 0;
    rx_crc_ = 0;
    raw_.clear();
}

void FrameParser::reset()
{
    reset_frame();
    events_.clear();
}

void FrameParser::rescan(std::deque<uint8_t>& input)
{
    input.insert(input.begin(), raw_.begin(), raw_.end());
    reset_frame();
}

void FrameParser::add_event(Result result, uint8_t error_cmd, Frame& frame)
{
    Event event;
    event.result = result;
    event.error_cmd = error_cmd;
    event.frame.cmd = frame.cmd;
    event.frame.payload.swap(frame.payload);
    events_.push_back(event);
}

void FrameParser::push(const uint8_t* data, size_t len, uint64_t now_ms)
{
    if (data == nullptr || len == 0)
    {
        return;
    }
    expire_stale_frame(now_ms);
    std::deque<uint8_t> fresh(data, data + len);
    process(fresh);
    last_byte_ms_ = now_ms;
}

void FrameParser::expire_stale_frame(uint64_t now_ms)
{
    if (state_ == State::WAIT_HEADER_0 || now_ms - last_byte_ms_ <= kFrameInterByteTimeoutMs)
    {
        return;
    }
    std::deque<uint8_t> stale(raw_.begin(), raw_.end());
    if (state_ != State::WAIT_HEADER_1)
    {
        Frame none;
        none.cmd = cmd_;
        add_event(Result::TIMEOUT, cmd_, none);
    }
    reset_frame();
    process(stale);
    reset_frame();
}

void FrameParser::process(std::deque<uint8_t>& input)
{
    Frame frame;
    frame.cmd = 0;
    while (!input.empty())
    {
        const uint8_t byte = input.front();
        input.pop_front();
        const uint8_t cmd = cmd_;
        const Result res = step(byte, frame, input);
        if (res != Result::NONE)
        {
            if (res != Result::FRAME)
            {
                frame.cmd = cmd;
            }
            add_event(res, cmd, frame);
            frame.payload.clear();
        }
    }
}

FrameParser::Result FrameParser::next(Frame& out)
{
    if (events_.empty())
    {
        return Result::NONE;
    }
    Event event = events_.front();
    events_.pop_front();
    if (event.result == Result::CRC_ERROR)
    {
        last_error_cmd_ = event.error_cmd;
    }
    out.cmd = event.frame.cmd;
    out.payload.swap(event.frame.payload);
    return event.result;
}

FrameParser::Result FrameParser::step(uint8_t byte, Frame& out, std::deque<uint8_t>& input)
{
    static const StepHandler kHandlers[] = {
        &FrameParser::on_header_0, &FrameParser::on_header_1, &FrameParser::on_cmd,     &FrameParser::on_len_low,
        &FrameParser::on_len_high, &FrameParser::on_payload,  &FrameParser::on_crc_low, &FrameParser::on_crc_high,
    };
    if (state_ != State::WAIT_HEADER_0 && state_ != State::WAIT_HEADER_1)
    {
        raw_.push_back(byte);
    }
    const size_t index = static_cast<size_t>(state_);
    if (index >= sizeof(kHandlers) / sizeof(kHandlers[0]))
    {
        reset_frame();
        return Result::NONE;
    }
    return (this->*kHandlers[index])(byte, out, input);
}

FrameParser::Result FrameParser::on_header_0(uint8_t byte, Frame&, std::deque<uint8_t>&)
{
    if (byte == kFrameHeader0)
    {
        state_ = State::WAIT_HEADER_1;
    }
    return Result::NONE;
}

FrameParser::Result FrameParser::on_header_1(uint8_t byte, Frame&, std::deque<uint8_t>&)
{
    if (byte == kFrameHeader1)
    {
        state_ = State::WAIT_CMD;
    }
    else if (byte != kFrameHeader0)
    {
        state_ = State::WAIT_HEADER_0;
    }
    return Result::NONE;
}

FrameParser::Result FrameParser::on_cmd(uint8_t byte, Frame&, std::deque<uint8_t>&)
{
    cmd_ = byte;
    state_ = State::WAIT_LEN_LOW;
    return Result::NONE;
}

FrameParser::Result FrameParser::on_len_low(uint8_t byte, Frame&, std::deque<uint8_t>&)
{
    len_ = byte;
    state_ = State::WAIT_LEN_HIGH;
    return Result::NONE;
}

FrameParser::Result FrameParser::on_len_high(uint8_t byte, Frame&, std::deque<uint8_t>& input)
{
    len_ = with_high_byte(len_, byte);
    if (len_ > kFrameMaxPayload)
    {
        rescan(input);
        return Result::LEN_ERROR;
    }
    raw_.reserve(kCmdLenSize + static_cast<size_t>(len_) + kCrcSize);
    state_ = (len_ == 0) ? State::WAIT_CRC_LOW : State::WAIT_PAYLOAD;
    return Result::NONE;
}

FrameParser::Result FrameParser::on_payload(uint8_t, Frame&, std::deque<uint8_t>&)
{
    if (raw_.size() >= kCmdLenSize + static_cast<size_t>(len_))
    {
        state_ = State::WAIT_CRC_LOW;
    }
    return Result::NONE;
}

FrameParser::Result FrameParser::on_crc_low(uint8_t byte, Frame&, std::deque<uint8_t>&)
{
    rx_crc_ = byte;
    state_ = State::WAIT_CRC_HIGH;
    return Result::NONE;
}

FrameParser::Result FrameParser::on_crc_high(uint8_t byte, Frame& out, std::deque<uint8_t>& input)
{
    rx_crc_ = with_high_byte(rx_crc_, byte);
    const size_t covered = kCmdLenSize + static_cast<size_t>(len_);
    if (crc16_ccitt_false(raw_.data(), covered) != rx_crc_)
    {
        rescan(input);
        return Result::CRC_ERROR;
    }
    out.cmd = cmd_;
    out.payload.assign(raw_.begin() + kCmdLenSize, raw_.begin() + covered);
    reset_frame();
    return Result::FRAME;
}
}

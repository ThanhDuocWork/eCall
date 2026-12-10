#ifndef _UART_PORT_H_
#define _UART_PORT_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace ota
{
class UartPort
{
public:
    // Create a closed UART port
    UartPort();

    // Close the port if it is still open
    ~UartPort();

    UartPort(const UartPort&) = delete;
    UartPort& operator=(const UartPort&) = delete;

    // Open the device as 115200 8N1 raw, false on failure; only the first failure after a success is logged as error
    bool open(const std::string& device);

    // Close the device if open
    void close();

    // Return true when the device is open
    bool is_open() const;

    // Write all bytes to the device (thread safe), false on failure or timeout
    bool write(const std::vector<uint8_t>& data);

    // Wait up to timeout_ms for data, returns bytes read, 0 on timeout, -1 on error
    int read(uint8_t* buffer, size_t size, int timeout_ms);

private:
    std::atomic<int> fd_;
    bool open_fail_logged_;
    std::mutex write_mutex_;
};
}

#endif

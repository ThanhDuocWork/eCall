#include "UartPort.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include "Logger.h"

namespace
{
const char* const kLogTag = "UartPort";
}

namespace ota
{
namespace
{
constexpr int kUartWriteTimeoutMs = 1000;
constexpr int kPollReady = 1;
constexpr int kPollTimeout = 0;
constexpr int kPollError = -1;

void make_raw_8n1(struct termios& tty)
{
    cfmakeraw(&tty);
    tty.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tty.c_cflag |= CS8 | CLOCAL | CREAD;
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;
}

bool configure_termios(int fd, const std::string& device, utils::LogState fail_level)
{
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0)
    {
        utils::print_log(fail_level, kLogTag, __func__, __LINE__, "tcgetattr %s failed: %s", device.c_str(),
                         strerror(errno));
        return false;
    }
    make_raw_8n1(tty);
    if (cfsetispeed(&tty, B115200) != 0 || cfsetospeed(&tty, B115200) != 0)
    {
        utils::print_log(fail_level, kLogTag, __func__, __LINE__, "Set baudrate on %s failed: %s", device.c_str(),
                         strerror(errno));
        return false;
    }
    if (tcsetattr(fd, TCSANOW, &tty) != 0)
    {
        utils::print_log(fail_level, kLogTag, __func__, __LINE__, "tcsetattr %s failed: %s", device.c_str(),
                         strerror(errno));
        return false;
    }
    return true;
}

bool wait_writable(int fd)
{
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLOUT;
    pfd.revents = 0;
    int ret = poll(&pfd, 1, kUartWriteTimeoutMs);
    if (ret == 0)
    {
        printLog_E("UART write timeout");
        return false;
    }
    if (ret < 0 && errno != EINTR)
    {
        printLog_E("UART poll for write failed: %s", strerror(errno));
        return false;
    }
    if (ret > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)))
    {
        printLog_E("UART write error event 0x%x", pfd.revents);
        return false;
    }
    return true;
}

bool write_all(int fd, const std::vector<uint8_t>& data)
{
    size_t written = 0;
    while (written < data.size())
    {
        ssize_t n = ::write(fd, data.data() + written, data.size() - written);
        if (n > 0)
        {
            written += static_cast<size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR)
        {
            continue;
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
        {
            printLog_E("UART write failed: %s", strerror(errno));
            return false;
        }
        if (!wait_writable(fd))
        {
            return false;
        }
    }
    return true;
}

int wait_readable(int fd, int timeout_ms, short& revents)
{
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int ret = poll(&pfd, 1, timeout_ms);
    revents = pfd.revents;
    if (ret == 0)
    {
        return kPollTimeout;
    }
    if (ret < 0)
    {
        if (errno == EINTR)
        {
            return kPollTimeout;
        }
        printLog_E("UART poll for read failed: %s", strerror(errno));
        return kPollError;
    }
    if (!(revents & POLLIN))
    {
        printLog_E("UART read error event 0x%x", revents);
        return kPollError;
    }
    return kPollReady;
}

int read_available(int fd, uint8_t* buffer, size_t size, short revents)
{
    ssize_t n = ::read(fd, buffer, size);
    if (n < 0)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        {
            return 0;
        }
        printLog_E("UART read failed: %s", strerror(errno));
        return -1;
    }
    if (n == 0 && (revents & POLLHUP))
    {
        printLog_E("UART hang up");
        return -1;
    }
    return static_cast<int>(n);
}
}

UartPort::UartPort() : fd_(-1), open_fail_logged_(false)
{
}

UartPort::~UartPort()
{
    close();
}

bool UartPort::open(const std::string& device)
{
    close();

    const utils::LogState fail_level = open_fail_logged_ ? utils::LogState::DEBUG : utils::LogState::ERR;
    int fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0)
    {
        utils::print_log(fail_level, kLogTag, __func__, __LINE__, "Open %s failed: %s", device.c_str(),
                         strerror(errno));
        open_fail_logged_ = true;
        return false;
    }
    if (!configure_termios(fd, device, fail_level))
    {
        open_fail_logged_ = true;
        ::close(fd);
        return false;
    }
    if (tcflush(fd, TCIOFLUSH) != 0)
    {
        printLog_W("tcflush %s failed: %s", device.c_str(), strerror(errno));
    }

    fd_ = fd;
    open_fail_logged_ = false;
    printLog_I("Opened %s at 115200 8N1 raw", device.c_str());
    return true;
}

void UartPort::close()
{
    int fd = fd_.exchange(-1);
    if (fd >= 0)
    {
        if (::close(fd) != 0)
        {
            printLog_E("Close UART failed: %s", strerror(errno));
        }
    }
}

bool UartPort::is_open() const
{
    return fd_ >= 0;
}

bool UartPort::write(const std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(write_mutex_);
    int fd = fd_;
    if (fd < 0)
    {
        printLog_E("UART is not open");
        return false;
    }
    if (!write_all(fd, data))
    {
        return false;
    }
    if (tcdrain(fd) != 0)
    {
        printLog_W("tcdrain failed: %s", strerror(errno));
    }
    return true;
}

int UartPort::read(uint8_t* buffer, size_t size, int timeout_ms)
{
    int fd = fd_;
    if (fd < 0 || buffer == nullptr || size == 0)
    {
        return -1;
    }
    short revents = 0;
    const int ready = wait_readable(fd, timeout_ms, revents);
    if (ready != kPollReady)
    {
        return ready;
    }
    return read_available(fd, buffer, size, revents);
}
}

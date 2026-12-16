#include "St7735.hpp"

#include <array>

namespace {

constexpr std::uint8_t kCmdSwReset = 0x01U;
constexpr std::uint8_t kCmdSleepOut = 0x11U;
constexpr std::uint8_t kCmdDisplayInversionOff = 0x20U;
constexpr std::uint8_t kCmdDisplayInversionOn = 0x21U;
constexpr std::uint8_t kCmdDisplayOn = 0x29U;
constexpr std::uint8_t kCmdColumnAddressSet = 0x2AU;
constexpr std::uint8_t kCmdRowAddressSet = 0x2BU;
constexpr std::uint8_t kCmdMemoryWrite = 0x2CU;
constexpr std::uint8_t kCmdMemoryAccessControl = 0x36U;
constexpr std::uint8_t kCmdPixelFormat = 0x3AU;
constexpr std::uint8_t kCmdFrameRateNormal = 0xB1U;
constexpr std::uint8_t kCmdFrameRateIdle = 0xB2U;
constexpr std::uint8_t kCmdFrameRatePartial = 0xB3U;
constexpr std::uint8_t kCmdDisplayInversionControl = 0xB4U;
constexpr std::uint8_t kCmdPowerControl1 = 0xC0U;
constexpr std::uint8_t kCmdPowerControl2 = 0xC1U;
constexpr std::uint8_t kCmdPowerControl3 = 0xC2U;
constexpr std::uint8_t kCmdPowerControl4 = 0xC3U;
constexpr std::uint8_t kCmdPowerControl5 = 0xC4U;
constexpr std::uint8_t kCmdVcomControl1 = 0xC5U;
constexpr std::uint8_t kCmdPositiveGamma = 0xE0U;
constexpr std::uint8_t kCmdNegativeGamma = 0xE1U;
#ifndef CLIGHT_ST7735_CHUNK_BYTES
#define CLIGHT_ST7735_CHUNK_BYTES 16384U
#endif
constexpr std::size_t kMaxBitmapChunkBytes = CLIGHT_ST7735_CHUNK_BYTES;
static_assert(kMaxBitmapChunkBytes > 0 && kMaxBitmapChunkBytes % 2 == 0);

} // namespace

St7735::St7735(Spi &bus,
               Gpio &chipSelect,
               Gpio &dataCommand,
               Gpio *reset,
               Gpio *backlight,
               std::uint16_t width,
               std::uint16_t height,
               std::uint8_t memoryAccessControl,
               std::uint16_t xOffset,
               std::uint16_t yOffset,
               std::uint32_t busFrequencyHz,
               DelayCallback delay,
               bool displayInversion)
    : bus_(bus),
      chipSelect_(chipSelect),
      dataCommand_(dataCommand),
      reset_(reset),
      backlight_(backlight),
      size_{width, height},
      memoryAccessControl_(memoryAccessControl),
      xOffset_(xOffset),
      yOffset_(yOffset),
      busFrequencyHz_(busFrequencyHz),
      delay_(delay),
      displayInversion_(displayInversion)
{
}

Status St7735::init()
{
    auto status = bus_.init(SpiMode::Mode0, busFrequencyHz_);
    if (status != Status::Ok) {
        return status;
    }
    status = chipSelect_.initOutput();
    if (status != Status::Ok) {
        return status;
    }
    status = dataCommand_.initOutput();
    if (status != Status::Ok) {
        return status;
    }
    chipSelect_.write(true);
    dataCommand_.write(true);
    delayMs(50U);

    if (reset_ != nullptr) {
        status = reset_->initOutput();
        if (status != Status::Ok) {
            return status;
        }
        reset_->write(true);
        delayMs(10U);
        reset_->write(false);
        delayMs(50U);
        reset_->write(true);
        delayMs(120U);
    }
    status = writeCommand(kCmdSwReset);
    if (status != Status::Ok) {
        return status;
    }
    delayMs(120U);

    if (backlight_ != nullptr) {
        status = backlight_->initOutput();
        if (status != Status::Ok) {
            return status;
        }
        backlight_->write(true);
    }

    status = writeCommand(kCmdSleepOut);
    if (status != Status::Ok) {
        return status;
    }
    delayMs(120U);

    const std::array<std::uint8_t, 3> framerate = {0x01U, 0x0AU, 0x0AU};
    status = writeCommand(kCmdFrameRateNormal);
    if (status != Status::Ok || writeData(ByteView(framerate.data(), framerate.size())) != Status::Ok) {
        return Status::Error;
    }
    status = writeCommand(kCmdFrameRateIdle);
    if (status != Status::Ok || writeData(ByteView(framerate.data(), framerate.size())) != Status::Ok) {
        return Status::Error;
    }
    {
        const std::array<std::uint8_t, 6> partial = {0x01U, 0x2CU, 0x2DU, 0x01U, 0x2CU, 0x2DU};
        status = writeCommand(kCmdFrameRatePartial);
        if (status != Status::Ok || writeData(ByteView(partial.data(), partial.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    status = writeCommand(kCmdDisplayInversionControl);
    if (status != Status::Ok || writeDataByte(0x00U) != Status::Ok) {
        return Status::Error;
    }
    {
        const std::array<std::uint8_t, 3> pwr1 = {0xA2U, 0x02U, 0x84U};
        status = writeCommand(kCmdPowerControl1);
        if (status != Status::Ok || writeData(ByteView(pwr1.data(), pwr1.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    status = writeCommand(kCmdPowerControl2);
    if (status != Status::Ok || writeDataByte(0xC5U) != Status::Ok) {
        return Status::Error;
    }
    {
        const std::array<std::uint8_t, 2> pwr3 = {0x0AU, 0x00U};
        status = writeCommand(kCmdPowerControl3);
        if (status != Status::Ok || writeData(ByteView(pwr3.data(), pwr3.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    {
        const std::array<std::uint8_t, 2> pwr4 = {0x8AU, 0x2AU};
        status = writeCommand(kCmdPowerControl4);
        if (status != Status::Ok || writeData(ByteView(pwr4.data(), pwr4.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    {
        const std::array<std::uint8_t, 2> pwr5 = {0x8AU, 0xEEU};
        status = writeCommand(kCmdPowerControl5);
        if (status != Status::Ok || writeData(ByteView(pwr5.data(), pwr5.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    status = writeCommand(kCmdVcomControl1);
    if (status != Status::Ok || writeDataByte(0x0EU) != Status::Ok) {
        return Status::Error;
    }
    status = writeCommand(displayInversion_ ? kCmdDisplayInversionOn : kCmdDisplayInversionOff);
    if (status != Status::Ok) {
        return status;
    }
    status = writeCommand(kCmdMemoryAccessControl);
    if (status != Status::Ok || writeDataByte(memoryAccessControl_) != Status::Ok) {
        return Status::Error;
    }
    status = writeCommand(kCmdPixelFormat);
    if (status != Status::Ok || writeDataByte(0x05U) != Status::Ok) {
        return Status::Error;
    }
    {
        const std::array<std::uint8_t, 16> gamma = {
            0x02U, 0x1CU, 0x07U, 0x12U, 0x37U, 0x32U, 0x29U, 0x2DU,
            0x29U, 0x25U, 0x2BU, 0x39U, 0x00U, 0x01U, 0x03U, 0x10U
        };
        status = writeCommand(kCmdPositiveGamma);
        if (status != Status::Ok || writeData(ByteView(gamma.data(), gamma.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    {
        const std::array<std::uint8_t, 16> gamma = {
            0x03U, 0x1DU, 0x07U, 0x06U, 0x2EU, 0x2CU, 0x29U, 0x2DU,
            0x2EU, 0x2EU, 0x37U, 0x3FU, 0x00U, 0x00U, 0x02U, 0x10U
        };
        status = writeCommand(kCmdNegativeGamma);
        if (status != Status::Ok || writeData(ByteView(gamma.data(), gamma.size())) != Status::Ok) {
            return Status::Error;
        }
    }
    {
        const std::array<std::uint8_t, 4> fullCols = {0x00U, 0x00U, 0x00U, 161U};
        const std::array<std::uint8_t, 4> fullRows = {0x00U, 0x00U, 0x00U, 161U};
        if (writeCommand(kCmdColumnAddressSet) == Status::Ok &&
            writeData(ByteView(fullCols.data(), fullCols.size())) == Status::Ok &&
            writeCommand(kCmdRowAddressSet) == Status::Ok &&
            writeData(ByteView(fullRows.data(), fullRows.size())) == Status::Ok &&
            writeCommand(kCmdMemoryWrite) == Status::Ok) {
            std::array<std::uint8_t, 2048> zeros{};
            std::uint32_t rem = 162U * 162U;
            while (rem > 0U) {
                const std::uint32_t px = (rem > 1024U) ? 1024U : rem;
                if (writeData(ByteView(zeros.data(), px * 2U)) != Status::Ok) {
                    break;
                }
                rem -= px;
            }
        }
    }
    status = writeCommand(kCmdDisplayOn);
    if (status != Status::Ok) {
        return status;
    }
    delayMs(20U);
    return Status::Ok;
}

Status St7735::clear()
{
    return fill(0x0000U);
}

Status St7735::fill(std::uint16_t color)
{
    auto status = setWindow(0U, 0U, size_.width, size_.height);
    if (status != Status::Ok) {
        return status;
    }
    status = writeCommand(kCmdMemoryWrite);
    if (status != Status::Ok) {
        return status;
    }

    std::array<std::uint8_t, 128> chunk{};
    for (std::size_t index = 0; index < chunk.size(); index += 2U) {
        chunk[index] = static_cast<std::uint8_t>(color >> 8U);
        chunk[index + 1U] = static_cast<std::uint8_t>(color & 0xFFU);
    }
    std::uint32_t remaining = static_cast<std::uint32_t>(size_.width) * size_.height;
    while (remaining > 0U) {
        const std::uint32_t pixels = (remaining > (chunk.size() / 2U)) ? (chunk.size() / 2U) : remaining;
        status = writeData(ByteView(chunk.data(), pixels * 2U));
        if (status != Status::Ok) {
            return status;
        }
        remaining -= pixels;
    }
    return Status::Ok;
}

Status St7735::drawPixel(std::uint16_t x, std::uint16_t y, std::uint16_t color)
{
    if ((x >= size_.width) || (y >= size_.height)) {
        return Status::Param;
    }
    auto status = setWindow(x, y, 1U, 1U);
    if (status != Status::Ok) {
        return status;
    }
    status = writeCommand(kCmdMemoryWrite);
    if (status != Status::Ok) {
        return status;
    }
    const std::array<std::uint8_t, 2> pixel = {
        static_cast<std::uint8_t>(color >> 8U),
        static_cast<std::uint8_t>(color & 0xFFU),
    };
    return writeData(ByteView(pixel.data(), pixel.size()));
}

Status St7735::drawBitmap(std::uint16_t x,
                          std::uint16_t y,
                          std::uint16_t width,
                          std::uint16_t height,
                          ByteView bitmap)
{
    if (((x + width) > size_.width) || ((y + height) > size_.height)) {
        return Status::Param;
    }
    const std::size_t requiredBytes = static_cast<std::size_t>(width) * height * 2U;
    if (bitmap.size() < requiredBytes) {
        return Status::Param;
    }
    auto status = setWindow(x, y, width, height);
    if (status != Status::Ok) {
        return status;
    }
    status = writeCommand(kCmdMemoryWrite);
    if (status != Status::Ok) {
        return status;
    }
    std::size_t offset = 0U;
    while (offset < requiredBytes) {
        const std::size_t remaining = requiredBytes - offset;
        const std::size_t chunkBytes = (remaining > kMaxBitmapChunkBytes) ? kMaxBitmapChunkBytes : remaining;
        status = writeData(ByteView(bitmap.data() + offset, chunkBytes));
        if (status != Status::Ok) {
            return status;
        }
        offset += chunkBytes;
    }
    return Status::Ok;
}

Status St7735::writeCommand(std::uint8_t command) const
{
    chipSelect_.write(false);
    dataCommand_.write(false);
    const auto status = bus_.write(ByteView(&command, 1U));
    chipSelect_.write(true);
    return status;
}

Status St7735::writeData(ByteView data) const
{
    chipSelect_.write(false);
    dataCommand_.write(true);
    const auto status = bus_.write(data);
    chipSelect_.write(true);
    return status;
}

Status St7735::writeDataByte(std::uint8_t data) const
{
    return writeData(ByteView(&data, 1U));
}

Status St7735::setWindow(std::uint16_t x, std::uint16_t y, std::uint16_t width, std::uint16_t height) const
{
    const std::uint16_t xStart = static_cast<std::uint16_t>(x + xOffset_);
    const std::uint16_t xEnd = static_cast<std::uint16_t>(x + width - 1U + xOffset_);
    const std::uint16_t yStart = static_cast<std::uint16_t>(y + yOffset_);
    const std::uint16_t yEnd = static_cast<std::uint16_t>(y + height - 1U + yOffset_);

    std::array<std::uint8_t, 4> payload = {
        static_cast<std::uint8_t>(xStart >> 8U),
        static_cast<std::uint8_t>(xStart & 0xFFU),
        static_cast<std::uint8_t>(xEnd >> 8U),
        static_cast<std::uint8_t>(xEnd & 0xFFU),
    };
    auto status = writeCommand(kCmdColumnAddressSet);
    if (status != Status::Ok) {
        return status;
    }
    status = writeData(ByteView(payload.data(), payload.size()));
    if (status != Status::Ok) {
        return status;
    }
    payload = {
        static_cast<std::uint8_t>(yStart >> 8U),
        static_cast<std::uint8_t>(yStart & 0xFFU),
        static_cast<std::uint8_t>(yEnd >> 8U),
        static_cast<std::uint8_t>(yEnd & 0xFFU),
    };
    status = writeCommand(kCmdRowAddressSet);
    if (status != Status::Ok) {
        return status;
    }
    return writeData(ByteView(payload.data(), payload.size()));
}

void St7735::delayMs(std::uint32_t ms) const
{
    if (delay_ != nullptr) {
        delay_(ms);
        return;
    }
    for (std::uint32_t loops = ms * 8000U; loops > 0U; --loops) {
        __asm__ volatile("" ::: "memory");
    }
}

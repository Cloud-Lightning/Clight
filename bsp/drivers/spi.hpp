#pragma once

#include "bsp_spi.h"

namespace bsp {

class Spi {
public:
    explicit Spi(bsp_spi_instance_t instance) : instance_(instance) {}

    int Init() const
    {
        return bsp_spi_init(instance_, BSP_SPI_MODE_3, 0U, BSP_SPI_BIT_ORDER_MSB_FIRST, BSP_TRANSFER_MODE_BLOCKING, BSP_IRQ_PRIORITY_DEFAULT);
    }

    int Transfer(const uint8_t *tx_data, uint8_t *rx_data, uint16_t size, uint32_t timeout_ms = 0xFFFFFFFFUL) const
    {
        (void) timeout_ms;
        return bsp_spi_transfer(instance_, tx_data, rx_data, size);
    }

    int Transmit(const uint8_t *tx_data, uint16_t size, uint32_t timeout_ms = 0xFFFFFFFFUL) const
    {
        (void) timeout_ms;
        return bsp_spi_transfer(instance_, tx_data, nullptr, size);
    }

    int Receive(uint8_t *rx_data, uint16_t size, uint32_t timeout_ms = 0xFFFFFFFFUL) const
    {
        (void) timeout_ms;
        return bsp_spi_transfer(instance_, nullptr, rx_data, size);
    }

private:
    bsp_spi_instance_t instance_;
};

} // namespace bsp

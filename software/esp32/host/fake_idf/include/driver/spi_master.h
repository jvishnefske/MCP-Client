// Host stand-in for ESP-IDF's driver/spi_master.h: each transaction goes to the simulated device the test attached.
#ifndef FAKE_IDF_DRIVER_SPI_MASTER_H
#define FAKE_IDF_DRIVER_SPI_MASTER_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

using spi_host_device_t = int;  // an enumeration in ESP-IDF; the firmware stores it in an int
constexpr spi_host_device_t SPI1_HOST = 0;
constexpr spi_host_device_t SPI2_HOST = 1;
constexpr spi_host_device_t SPI3_HOST = 2;
#define HSPI_HOST SPI2_HOST
#define VSPI_HOST SPI3_HOST

#define SPICOMMON_BUSFLAG_SCLK (1 << 1)
#define SPICOMMON_BUSFLAG_MISO (1 << 2)
#define SPICOMMON_BUSFLAG_MOSI (1 << 3)

struct spi_bus_config_t {
    int mosi_io_num;
    int miso_io_num;
    int sclk_io_num;
    int quadwp_io_num;
    int quadhd_io_num;
    int max_transfer_sz;
    uint32_t flags;
    int intr_flags;
};

#define SPI_DEVICE_NO_DUMMY (1 << 6)

struct spi_transaction_t;
using transaction_cb_t = void (*)(spi_transaction_t* trans);

struct spi_device_interface_config_t {
    uint8_t command_bits;
    uint8_t address_bits;
    uint8_t dummy_bits;
    uint8_t mode;
    uint16_t duty_cycle_pos;
    uint16_t cs_ena_pretrans;
    uint8_t cs_ena_posttrans;
    int clock_speed_hz;
    int input_delay_ns;
    int spics_io_num;
    uint32_t flags;
    int queue_size;
    transaction_cb_t pre_cb;
    transaction_cb_t post_cb;
};

struct spi_transaction_t {
    uint32_t flags;
    uint16_t cmd;
    uint64_t addr;
    size_t length;    // bits
    size_t rxlength;  // bits, 0 = same as length
    void* user;
    const void* tx_buffer;
    void* rx_buffer;
};

using spi_device_handle_t = struct spi_device_t*;

esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t* bus_config, int dma_chan);
esp_err_t spi_bus_free(spi_host_device_t host);
esp_err_t spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t* dev_config,
                             spi_device_handle_t* handle);
esp_err_t spi_bus_remove_device(spi_device_handle_t handle);
esp_err_t spi_device_transmit(spi_device_handle_t handle, spi_transaction_t* trans_desc);

#endif

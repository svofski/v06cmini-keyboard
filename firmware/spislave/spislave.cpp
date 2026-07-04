#include <cstdio>
#include <array>
#include <time.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "pico/multicore.h"

#include "config.h"

extern void pio_spi_slave_init(PIO * pio, uint * sm, uint * offset);

#define PIN_MODKEYS_MASK  ((1<<(PIN_SS))|(1<<(PIN_US))|(1<<(PIN_RUSLAT))|(1<<(PIN_VVOD))|(1<<(PIN_SBROS)))
#define PIN_INDRUS_MASK (1<<(PIN_INDRUS))

constexpr int row_pins[8] = MATRIX_ROW_PINS;
constexpr int col_pins[8] = MATRIX_COL_PINS;

// modkey bits for portc
constexpr uint8_t PC_MODKEYS_LSB = 5;
constexpr uint8_t PC_BIT_SS = (1<<5);
constexpr uint8_t PC_BIT_US = (1<<6);
constexpr uint8_t PC_BIT_RUSLAT = (1<<7);
constexpr uint8_t PC_MODKEYS_MASK = (PC_BIT_SS | PC_BIT_US | PC_BIT_RUSLAT);

constexpr uint8_t PC_BIT_INDRUS = 3;
constexpr uint8_t PC_BIT_INDRUS_MASK = 1 << PC_BIT_INDRUS;

std::array<uint8_t, 256> debug;
volatile size_t debug_i = 0;
uint8_t rxbyte[4];
uint16_t txbyte;

uint8_t last_cmd = 0;

inline void select_columns(uint8_t w8)
{
    gpio_put_masked(0xff00, w8 << 8);
}

//void __time_critical_func(reset_spi)()
//{
//    spi_init(SPI_PORT, 1000*1000);
//    spi_set_format(SPI_PORT, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST); 
//    spi_set_slave(SPI_PORT, true);
//}

PIO pio;
uint sm;
uint offset;

void __time_critical_func(core1_task)()
{
//    PIO pio;
//    uint sm;

    pio_spi_slave_init(&pio, &sm, &offset);

    uint32_t pc = pio_sm_get_pc(pio, sm);
    printf("State Machine PC: %u offset=%u\n", pc, offset);

    printf("PINCTRL   = %08lx\n", pio->sm[sm].pinctrl);
    printf("EXECCTRL  = %08lx\n", pio->sm[sm].execctrl);
    printf("SHIFTCTRL = %08lx\n", pio->sm[sm].shiftctrl);

    //pio_sm_put(pio, sm, 0xdeadc0de); 
    //pio_sm_put(pio, sm, 0xdeadc0de); 

    for(;;) {
        // prepare data
        uint32_t all = gpio_get_all();
        uint8_t rows = all & 0xff;

        // RUSLAT|US|SS|000|SBROS|VVOD
        uint8_t modkeys = ((all >> MODKEYS_LSB) & 7) << PC_MODKEYS_LSB;

        modkeys |= (1 & (all >> PIN_VVOD)) << 0;
        modkeys |= (1 & (all >> PIN_SBROS)) << 1;

        // 0: read command
        txbyte = (modkeys << 8) | rows;
        //txbyte = 0x55aa; //(modkeys << 8) | rows;
        
        //spi_get_hw(SPI_PORT)->dr = (uint32_t)txbyte; // prime up tx buffer
        pio_sm_put(pio, sm, txbyte << 16);
        //pio_sm_put(pio, sm, 0xdeadc0de); 

        //    while (!spi_is_readable(SPI_PORT)) 
        //        tight_loop_contents();
        //    rxbyte[2] = gpio_get(PIN_CS);
        //

        uint16_t hw_data = (uint16_t)pio_sm_get_blocking(pio, sm);
        rxbyte[0] = hw_data & 0xff;
        rxbyte[1] = (hw_data >> 8) & 0xff;

        last_cmd = rxbyte[1];
        switch (last_cmd) {
            case 0xe5:
                // column select
                select_columns(rxbyte[0]);
                break;
            case 0xe6:
                // send rows (primed)
                break;
            case 0xe7:
                // read modkeys (primed)
                break;
            case 0xe8:
                // set rus/lat
                gpio_put(PIN_INDRUS, (rxbyte[0] >> PC_BIT_INDRUS) & 1);
                break;
        }

        for (size_t i = 0; i < 4; ++i) {
            if (debug_i < debug.size()) {
                debug[debug_i++] = rxbyte[i];
            }
        }

        //sleep_us(1000);
        //pc = pio_sm_get_pc(pio, sm);
        //printf("State Machine PC: %u offset=%u cmd=%02x %02x\n", pc, offset, rxbyte[0], rxbyte[1]);

        //// if we receive strange crap, fix it with a reset
        //if (last_cmd != 0xe5 && last_cmd != 0xe6 && last_cmd != 0xe7 && last_cmd != 0xe8) {
        //    printf("last_cmd=%02x, reset\n", last_cmd);
        //    reset_spi();
        //}
    }
}

int main()
{
    stdio_init_all();
    sleep_ms(4000);
    printf("v06c-mini-keyboard\n");

#define PLAY_DED 0

#if PLAY_DED
    gpio_set_function(PIN_MISO, GPIO_FUNC_SIO);
    gpio_set_function(PIN_CS,   GPIO_FUNC_SIO);
    gpio_set_function(PIN_SCK,  GPIO_FUNC_SIO);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_MISO, GPIO_IN);
    gpio_set_dir(PIN_CS,   GPIO_IN);
    gpio_set_dir(PIN_SCK,  GPIO_IN);
    gpio_set_dir(PIN_MOSI, GPIO_IN);

    gpio_disable_pulls(PIN_MISO);
    gpio_disable_pulls(PIN_CS);
    gpio_disable_pulls(PIN_SCK);
    gpio_disable_pulls(PIN_MOSI);

    for(;;) {
        printf("gruuuu...\n");
        sleep_us(1000000);
    };
#endif
    // bits 8..15 are columns/outputs
    // bits 0..7 are rows/inputs
    // modkeys are separate inputs
    // indrus is rus led output (0 = on)
    gpio_init_mask(0xffff | PIN_MODKEYS_MASK | PIN_INDRUS_MASK);
    for (int i = 0; i < 8; ++i) {
        gpio_set_dir(i, GPIO_IN);
        gpio_pull_down(i);

        gpio_set_dir(i + 8, GPIO_OUT);
        gpio_put(i + 8, 1);
        gpio_set_drive_strength(i + 8, GPIO_DRIVE_STRENGTH_12MA);
    }

    // modkeys
    gpio_set_dir_in_masked(PIN_MODKEYS_MASK);
    gpio_set_dir(PIN_INDRUS, GPIO_OUT);

    // indrus
    gpio_put(PIN_INDRUS, 1); // off

//    multicore_launch_core1(core1_task);
//
//    for (;;) {
//        sleep_ms(100);
//        uint32_t pc = pio_sm_get_pc(pio, sm);
//        printf("State Machine PC: %u offset=%u\n", pc, offset);
//    }


    core1_task();

    for (;;) {
        sleep_us(1000000);
    }

    // core0 has nothing to do, but we can print useful debug info
    for(;;) {
        if (debug_i == debug.size()) {
            ++debug_i; // stop collecting debug, stop printing stuff
            for (int i = 0; i < debug.size(); i += 4) {
                for (int n = 0; n < 4; ++n) {
                    printf("%02x ", debug[i + n]);
                }
                printf("\n");
            }
            printf("---\n");
            debug_i = 0;
        }
    }

    return 0;
}

#include "hardware/pio.h"
#include "spi_slave_duplex.pio.h"
#include "config.h"

void pio_spi_slave_init(PIO * pio, uint * sm, uint * _offset)
{
    *pio = pio0;
    uint offset = pio_add_program(*pio, &spi_slave_duplex_program);
    *_offset = offset;
    
    *sm = pio_claim_unused_sm(*pio, true);

    // Specific Pin Assignments
    const uint pin_mosi = PIN_MOSI;    // 16 + 0
    const uint pin_ss   = PIN_CS;      // 16 + 1
    const uint pin_sck  = PIN_SCK;     // 16 + 2
    const uint pin_miso = PIN_MISO;    // 16 + 3

    gpio_init(pin_miso);
    gpio_init(pin_mosi);
    gpio_init(pin_sck);
    gpio_init(pin_ss);

    gpio_disable_pulls(pin_miso);
    gpio_disable_pulls(pin_mosi);
    gpio_disable_pulls(pin_sck);
    gpio_pull_up(pin_sck);
    gpio_pull_up(pin_ss);

    gpio_set_function(pin_miso, GPIO_FUNC_PIO0);
    gpio_set_function(pin_mosi, GPIO_FUNC_PIO0);
    gpio_set_function(pin_sck,  GPIO_FUNC_PIO0);
    gpio_set_function(pin_ss,   GPIO_FUNC_PIO0);

    pio_sm_config c = spi_slave_duplex_program_get_default_config(offset);

    // 1. Map OUT and SET to MISO
    sm_config_set_out_pins(&c, pin_miso, 1);
    sm_config_set_set_pins(&c, pin_miso, 1);    // for pindirs too

    // 2. Map IN base to MOSI. 
    // This allows `in pins, 1` to read GPIO 16, and `wait x pin 2` to read GPIO 18.
    sm_config_set_in_pins(&c, pin_mosi);

    // 3. Map JMP to SS
    sm_config_set_jmp_pin(&c, pin_ss);  // "jmp pin" tests SS

    // 4. Configure FIFOs and Shifting for 16-bit Full Duplex
    // shift_right = false (MSB first), autopush/autopull = true, threshold = 16

    // AUTOPULL VERSION
    // does not stall but sends zeroes every other transaction
    // changing pull threshold to 16 locks up the sm
    //sm_config_set_out_shift(&c, false, true, 32); 
    //sm_config_set_in_shift(&c, false, true, 16);

    sm_config_set_out_shift(&c, false, false, 16);  // autopull = false
    sm_config_set_in_shift(&c, false, true, 16);

    //sm_config_set_out_shift(&c, false, false, 16); 
    //sm_config_set_in_shift(&c, false, false, 16);

    // 5. Initialize GPIO pads
    pio_gpio_init(*pio, pin_mosi);
    pio_gpio_init(*pio, pin_ss);
    pio_gpio_init(*pio, pin_sck);
    pio_gpio_init(*pio, pin_miso);

    // 6. Set initial directions
    pio_sm_set_consecutive_pindirs(*pio, *sm, pin_miso, 1, false); // MISO is input (High-Z)
    pio_sm_set_consecutive_pindirs(*pio, *sm, pin_mosi, 1, false); // MOSI is input
    pio_sm_set_consecutive_pindirs(*pio, *sm, pin_ss, 1, false);   // SS is input
    pio_sm_set_consecutive_pindirs(*pio, *sm, pin_sck, 1, false);  // SCK is input

    // 7. Start State Machine
    pio_sm_init(*pio, *sm, offset, &c);
    pio_sm_set_enabled(*pio, *sm, true);
}

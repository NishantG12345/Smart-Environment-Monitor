#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/adc.h" 
#include "esp_rom_sys.h"

extern "C" {
    #include "u8g2.h"
    #include "u8g2_esp32_hal.h"
}

#define DHT_PIN     GPIO_NUM_27
#define SDA_PIN     GPIO_NUM_21
#define SCL_PIN     GPIO_NUM_22

class DHT11 {
    gpio_num_t pin;
public:
    struct Values {
        int temp;
        int hum;
        bool valid;
    };

    DHT11(gpio_num_t p) {
        pin = p;
        gpio_set_direction(pin, GPIO_MODE_INPUT);
    }

    Values read() {
        uint8_t data[5] = {0,0,0,0,0};

        // Wake Up
        gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        gpio_set_level(pin, 0);
        vTaskDelay(20 / portTICK_PERIOD_MS);
        gpio_set_level(pin, 1);
        esp_rom_delay_us(30);
        gpio_set_direction(pin, GPIO_MODE_INPUT);

        
        portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
        portENTER_CRITICAL(&mux);

        int timeout = 0;
        while(gpio_get_level(pin) == 1) { if(timeout++ > 100) { portEXIT_CRITICAL(&mux); return {0,0,false}; } esp_rom_delay_us(1); }
        timeout = 0;
        while(gpio_get_level(pin) == 0) { if(timeout++ > 100) { portEXIT_CRITICAL(&mux); return {0,0,false}; } esp_rom_delay_us(1); }
        timeout = 0;
        while(gpio_get_level(pin) == 1) { if(timeout++ > 100) { portEXIT_CRITICAL(&mux); return {0,0,false}; } esp_rom_delay_us(1); }

        // Read Bits
        for(int i=0; i<40; i++) {
            timeout = 0;
            while(gpio_get_level(pin) == 0) { if(timeout++ > 100) { portEXIT_CRITICAL(&mux); return {0,0,false}; } esp_rom_delay_us(1); }
            
            int width = 0;
            while(gpio_get_level(pin) == 1) { if(width++ > 100) { portEXIT_CRITICAL(&mux); return {0,0,false}; } esp_rom_delay_us(1); }
            
            data[i/8] <<= 1;
            if(width > 28) 
            data[i/8] |= 1;
        }
        portEXIT_CRITICAL(&mux);

        if (data[4] == ((data[0] + data[1] + data[2] + data[3]) & 0xFF)) {
            return {data[2], data[0], true};
        }
        return {0,0,false};
    }
};


u8g2_t u8g2; 

void screen() {
    u8g2_esp32_hal_t u8g2_esp32_hal = U8G2_ESP32_HAL_DEFAULT;
    u8g2_esp32_hal.bus.i2c.sda = SDA_PIN;
    u8g2_esp32_hal.bus.i2c.scl = SCL_PIN;
    u8g2_esp32_hal_init(u8g2_esp32_hal);

    u8g2_Setup_ssd1306_i2c_128x64_noname_f(
        &u8g2, U8G2_R0,
        u8g2_esp32_i2c_byte_cb,
        u8g2_esp32_gpio_and_delay_cb
    );

    u8g2_InitDisplay(&u8g2); 
    u8g2_SetPowerSave(&u8g2, 0); 
    u8g2_ClearBuffer(&u8g2);
}

extern "C" void app_main(void)
{
    DHT11 sensor(DHT_PIN);
    screen();
    u8g2_SetFont(&u8g2, u8g2_font_logisoso28_tr); 

    adc1_config_width(ADC_WIDTH_BIT_12); 
    adc1_config_channel_atten(ADC1_CHANNEL_6, ADC_ATTEN_DB_11); // GPIO 34

    char tempStr[20];
    
    printf("--- SYSTEM START ---\n");

    while(true) {
        DHT11::Values r = sensor.read(); 

        int lightRaw = adc1_get_raw(ADC1_CHANNEL_6);
        int contrast = 255;
        if(lightRaw > 2000) {
            contrast = 255; 
        } else {
            contrast = 1;   
        }
        
        u8g2_SetContrast(&u8g2, contrast);


        u8g2_ClearBuffer(&u8g2);
        
        if(r.valid) {
            sprintf(tempStr, "%d C", r.temp);
            u8g2_DrawStr(&u8g2, 10, 45, tempStr);
            
            if(contrast == 255) {
               u8g2_DrawBox(&u8g2, 0, 60, 128, 4);
            } else {
               u8g2_DrawBox(&u8g2, 0, 60, 10, 4);
            }

        } else {
            u8g2_SetFont(&u8g2, u8g2_font_5x7_tr);
            u8g2_DrawStr(&u8g2, 0, 30, "Sensor Error");
            u8g2_SetFont(&u8g2, u8g2_font_logisoso28_tr);
        }

        u8g2_SendBuffer(&u8g2);
        
        printf("Light Raw: %d | Mode: %s | Temp: %d\n", 
               lightRaw, 
               (contrast == 255) ? "DAY" : "NIGHT", 
               r.temp);
        
        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }
}
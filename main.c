#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/display.h>
#include <zephyr/display/cfb.h>
#include <zephyr/sys/printk.h>
#include <stdio.h>
#include <stdbool.h>
#include <zephyr/drivers/gpio.h>

#define PIR_NODE DT_CHILD(DT_ALIAS(pir0), motion)
#define LED1_NODE DT_ALIAS(led0)
#define RELAY_NODE DT_CHILD(DT_ALIAS(relay0), relay)



static const struct gpio_dt_spec pir =
    GPIO_DT_SPEC_GET(PIR_NODE, gpios);
static const struct gpio_dt_spec led1 =
    GPIO_DT_SPEC_GET(LED1_NODE, gpios);
static const struct gpio_dt_spec relay =
    GPIO_DT_SPEC_GET(RELAY_NODE, gpios);
#define VCNL4040_NODE DT_NODELABEL(vcnl4040)
#define DELAY_MS 1000

#define VCNL4040_REG_ALS_CONF   0x00
#define VCNL4040_REG_ALS_DATA   0x09
#define VCNL4040_LUX_FACTOR     0.1f

#define OCCUPANCY_SCORE_MIN     0
#define OCCUPANCY_SCORE_MAX     100
#define OCCUPANCY_MOTION_STEP   20
#define OCCUPANCY_DECAY_STEP    1
#define OCCUPANCY_HIGH_SCORE_INTERVAL_SEC 2
#define OCCUPIED_THRESHOLD      40
#define VACANT_THRESHOLD        20

/* Set TEST_MODE to 1 to test climate classification with simulated_temp.
   Set TEST_MODE back to 0 to use the real SHT40 temperature. */
#define TEST_MODE 0

typedef enum {
    ROOM_VACANT,
    ROOM_OCCUPIED
} occupancy_state_t;

int main(void)
{
    printk("\n===============================\n");
    printk(" Smart Environment Dashboard\n");
    printk("===============================\n");

    /* ==========================
       Device Bindings
       ========================== */

    static const struct i2c_dt_spec vcnl_i2c =
        I2C_DT_SPEC_GET(VCNL4040_NODE);

    const struct device *const sht4x_dev =
        DEVICE_DT_GET_ANY(sensirion_sht4x);

    #define OLED_NODE DT_NODELABEL(oled)

const struct device *oled_dev =
    DEVICE_DT_GET(OLED_NODE);

    /* ==========================
       Hardware Checks
       ========================== */

    if (!device_is_ready(vcnl_i2c.bus)) {
        printk("ERROR : VCNL4040 I2C bus not ready!\n");
        return -1;
    }

    if (sht4x_dev == NULL || !device_is_ready(sht4x_dev)) {
        printk("ERROR : SHT40 not detected!\n");
        return -1;
    }

    if (oled_dev == NULL || !device_is_ready(oled_dev)) {
        printk("ERROR : OLED not detected!\n");
        return -1;
    }
/* Initialize PIR */
if (!gpio_is_ready_dt(&pir)) {
    printk("PIR GPIO not ready!\n");
    return -1;
}

if (gpio_pin_configure_dt(&pir, GPIO_INPUT) != 0) {
    printk("Failed to configure PIR pin!\n");
    return -1;
}
printk("PIR initialized successfully.\n");

/* Initialize onboard LED1 */
if (!gpio_is_ready_dt(&led1)) {
    printk("LED1 GPIO not ready!\n");
    return -1;
}

if (gpio_pin_configure_dt(&led1, GPIO_OUTPUT_INACTIVE) != 0) {
    printk("Failed to configure LED1 pin!\n");
    return -1;
}
printk("LED1 initialized successfully.\n");
    printk("SUCCESS : All devices detected.\n");
/* Initialize Relay */
if (!gpio_is_ready_dt(&relay)) {
    printk("Relay GPIO not ready!\n");
    return -1;
}

if (gpio_pin_configure_dt(&relay, GPIO_OUTPUT_INACTIVE) != 0) {
    printk("Failed to configure Relay!\n");
    return -1;
}

    /* ==========================
       OLED Initialization
       ========================== */

    display_set_pixel_format(oled_dev, PIXEL_FORMAT_MONO10);

    if (cfb_framebuffer_init(oled_dev)) {
        printk("Framebuffer initialization failed!\n");
        return -1;
    }

    cfb_framebuffer_clear(oled_dev, true);
    display_blanking_off(oled_dev);

    if (cfb_framebuffer_set_font(oled_dev, 0)) {
        printk("Could not load font.\n");
        return -1;
    }

    /* ==========================
       VCNL4040 Initialization
       ========================== */

    uint8_t als_init[3] = {
        VCNL4040_REG_ALS_CONF,
        0x00,
        0x00
    };

    int ret = i2c_write_dt(&vcnl_i2c,
                           als_init,
                           sizeof(als_init));

    if (ret != 0) {
        printk("Failed to initialize VCNL4040.\n");
        return -1;
    }

    printk("VCNL4040 Initialized\n");

    /* ==========================
       Variables
       ========================== */

    struct sensor_value temp;
    struct sensor_value hum;

    char str_temp_hum[32];
char str_lux_score[32];
    char str_occ_light[32];
    char str_climate_action[32];
    char climate_status[32];
    char climate_action[32];
    char climate_status_short[8];
    char climate_action_short[16];

    int occupancy_score = 0;
    int pir_high_seconds = 0;
    int previous_pir_state = 0;
    occupancy_state_t current_occupancy_state = ROOM_VACANT;
   bool light_on = false;
bool fan_on = false;
    /* ==========================
       Main Loop
       ========================== */

    while (1)
    {
        int current_pir_state = gpio_pin_get_dt(&pir) > 0;
        int new_motion_event =
            (current_pir_state && !previous_pir_state);

        /* --------------------------
           Occupancy Scoring

           A rising edge on the PIR signal means a new motion event was
           detected, so confidence increases immediately. Many PIR modules
           keep their output HIGH for several seconds after motion, so a
           pure rising-edge algorithm can get stuck at 20 because no new
           LOW-to-HIGH edge occurs while the module remains HIGH. To handle
           real PIR behavior, the score can also increase once every
           configured interval while the PIR remains HIGH. This avoids
           adding points every loop, but still lets repeated motion build
           occupancy confidence. When the PIR is LOW, confidence slowly
           decays once per loop.
           -------------------------- */

        if (new_motion_event) {
            occupancy_score += OCCUPANCY_MOTION_STEP;
            pir_high_seconds = 0;
        } else if (current_pir_state) {
            pir_high_seconds++;

            if (pir_high_seconds >= OCCUPANCY_HIGH_SCORE_INTERVAL_SEC) {
                occupancy_score += OCCUPANCY_MOTION_STEP;
                pir_high_seconds = 0;
            }
        } else if (!current_pir_state) {
            occupancy_score -= OCCUPANCY_DECAY_STEP;
            pir_high_seconds = 0;
        }

        if (occupancy_score > OCCUPANCY_SCORE_MAX) {
            occupancy_score = OCCUPANCY_SCORE_MAX;
        } else if (occupancy_score < OCCUPANCY_SCORE_MIN) {
            occupancy_score = OCCUPANCY_SCORE_MIN;
        }

        /* --------------------------
           Occupancy Hysteresis

           The room enters OCCUPIED only at the upper threshold and returns
           to VACANT only at the lower threshold. This prevents rapid state
           switching when the score is near one boundary.
           -------------------------- */

        if ((current_occupancy_state == ROOM_VACANT) &&
            (occupancy_score >= OCCUPIED_THRESHOLD)) {
            printk("Transition:\n");
            printk("VACANT -> OCCUPIED\n");

            current_occupancy_state = ROOM_OCCUPIED;
        } else if ((current_occupancy_state == ROOM_OCCUPIED) &&
                   (occupancy_score <= VACANT_THRESHOLD)) {
            printk("Transition:\n");
            printk("OCCUPIED -> VACANT\n");

            current_occupancy_state = ROOM_VACANT;
        }

        printk("Current PIR : %d\n",
               current_pir_state);

        printk("Previous PIR: %d\n",
               previous_pir_state);

        printk("New Event   : %s\n",
               new_motion_event ? "YES" : "NO");

        printk("Score       : %d\n",
               occupancy_score);

        printk("Occupied    : %s\n",
               current_occupancy_state == ROOM_OCCUPIED ?
               "YES" : "NO");

        previous_pir_state = current_pir_state;
        /* --------------------------
           Read VCNL4040
           -------------------------- */

        uint8_t light_cmd = VCNL4040_REG_ALS_DATA;
        uint8_t light_data[2];

        uint16_t raw_lux = 0;
        float lux = 0;

        ret = i2c_write_read_dt(&vcnl_i2c,
                                &light_cmd,
                                1,
                                light_data,
                                2);

        if (ret == 0)
        {
            raw_lux = (light_data[1] << 8) | light_data[0];
            lux = raw_lux * VCNL4040_LUX_FACTOR;
        }

        /* --------------------------
           Smart Light Control

           LED1 acts as the automatic room light. It turns ON only when the
           room is occupied and the measured ambient light is below 100 lux.
           Zephyr handles the board LED polarity through gpio_pin_set_dt().
           -------------------------- */

        light_on = ((current_occupancy_state == ROOM_OCCUPIED) &&
                    (lux < 100));

        gpio_pin_set_dt(&led1, light_on);
       
        /* --------------------------
   Smart Fan Control
   -------------------------- */


        /* --------------------------
           Read SHT40
           -------------------------- */

        sensor_sample_fetch(sht4x_dev);

        sensor_channel_get(sht4x_dev,
                           SENSOR_CHAN_AMBIENT_TEMP,
                           &temp);

        sensor_channel_get(sht4x_dev,
                           SENSOR_CHAN_HUMIDITY,
                           &hum);

        /* --------------------------
           Temperature Classification

           This recommendation module only classifies the measured SHT40
           temperature. It does not control HVAC hardware yet, but the
           climate_status and climate_action strings can be reused later
           when fan, heater, or AC automation is added.
           -------------------------- */

        double temperature_c = sensor_value_to_double(&temp);

#if TEST_MODE
        /* Temporary climate test input.
           Change simulated_temp to 18, 22, 26, 30, or 35 to verify the
           classification module without changing the real SHT40 read path. */
        float simulated_temp = 18.0;

        temperature_c = simulated_temp;
#endif

        if (temperature_c < 20) {
            snprintf(climate_status,
                     sizeof(climate_status),
                     "Cold");
            snprintf(climate_action,
                     sizeof(climate_action),
                     "Heating Recommended");
            snprintf(climate_status_short,
                     sizeof(climate_status_short),
                     "Cold");
            snprintf(climate_action_short,
                     sizeof(climate_action_short),
                     "Ht");
        } else if (temperature_c < 24) {
            snprintf(climate_status,
                     sizeof(climate_status),
                     "Cool");
            snprintf(climate_action,
                     sizeof(climate_action),
                     "No Action");
            snprintf(climate_status_short,
                     sizeof(climate_status_short),
                     "Cool");
            snprintf(climate_action_short,
                     sizeof(climate_action_short),
                     "No");
        } else if (temperature_c < 28) {
            snprintf(climate_status,
                     sizeof(climate_status),
                     "Comfortable");
            snprintf(climate_action,
                     sizeof(climate_action),
                     "No Action");
            snprintf(climate_status_short,
                     sizeof(climate_status_short),
                     "Comf");
            snprintf(climate_action_short,
                     sizeof(climate_action_short),
                     "No");
        } else if (temperature_c <= 32) {
            snprintf(climate_status,
                     sizeof(climate_status),
                     "Warm");
            snprintf(climate_action,
                     sizeof(climate_action),
                     "Fan Recommended");
            snprintf(climate_status_short,
                     sizeof(climate_status_short),
                     "Warm");
            snprintf(climate_action_short,
                     sizeof(climate_action_short),
                     "Fan");
        } else {
            snprintf(climate_status,
                     sizeof(climate_status),
                     "Hot");
            snprintf(climate_action,
                     sizeof(climate_action),
                     "AC Recommended");
            snprintf(climate_status_short,
                     sizeof(climate_status_short),
                     "Hot");
            snprintf(climate_action_short,
                     sizeof(climate_action_short),
                     "AC");
        }
if (current_occupancy_state == ROOM_OCCUPIED)
{
    if (temperature_c >= 30.0)
    {
        fan_on = true;
    }
    else if (temperature_c <= 28.0)
    {
        fan_on = false;
    }
}
else
{
    fan_on = false;
}

/* Drive the relay */
gpio_pin_set_dt(&relay, fan_on);
        /* --------------------------
           UART Output
           -------------------------- */

        printk("---------------------------------\n");

        printk("Temperature : %.1f C\n",
               temperature_c);

        printk("Climate     gpio_pin_set_dt(&relay: %s\n",
               climate_status);

        printk("Action      : %s\n",
               climate_action);

        printk("Humidity    : %.1f %%\n",
               sensor_value_to_double(&hum));

        printk("Lux         : %.1f lux\n",
               lux);

        printk("Occupancy Score : %d\n",
               occupancy_score);

        printk("Occupied State  : %s\n",
               current_occupancy_state == ROOM_OCCUPIED ?
               "OCCUPIED" : "VACANT");

        printk("Light : %s\n",
               light_on ? "ON" : "OFF");
        printk("Fan   : %s\n",
       fan_on ? "ON" : "OFF");

        /* --------------------------
           OLED Strings
           -------------------------- */

        snprintf(str_temp_hum,
                 sizeof(str_temp_hum),
                 "T%.1f H%.0f%%",
                 sensor_value_to_double(&temp),
                 sensor_value_to_double(&hum));

        snprintf(str_lux_score,
                 sizeof(str_lux_score),
                 "L%.0f S%d",
                 lux,
                 occupancy_score);

        snprintf(str_occ_light,
         sizeof(str_occ_light),
         "L:%s F:%s",
         light_on ? "ON" : "OFF",
         fan_on ? "ON" : "OFF");
        snprintf(str_climate_action,
                 sizeof(str_climate_action),
                 "C:%s A:%s",
                 climate_status_short,
                 climate_action_short);

        /* --------------------------
           OLED Update
           -------------------------- */

        cfb_framebuffer_clear(oled_dev, false);

        cfb_print(oled_dev, str_temp_hum, 0, 0);
cfb_print(oled_dev, str_lux_score, 0, 16);
cfb_print(oled_dev, str_occ_light, 0, 32);
cfb_print(oled_dev, str_climate_action, 0, 48);
        cfb_framebuffer_finalize(oled_dev);

        k_msleep(DELAY_MS);
    }

    return -1;
}

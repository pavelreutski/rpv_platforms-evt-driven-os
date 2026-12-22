#include MCU_CONFIG

#include <string.h>
#include <util/delay.h>

#include "spi.h"
#include "gpio.h"

#include "service.h"
#include "command.h"

#include "kernel_stdio.h"

typedef enum whls_wheel_u : uint8_t {

    WHL_LEFT   = 0,
    WHL_RIGHT  = 1,
    WHL_NOTSET = 255
} whls_wheel_t;

typedef union whls_state_u {
    
    uint8_t whls;

    struct {

        bool lesel : 1;
        bool risel : 1;

    } whl;
} whls_state_t;

static char const* whle_s     = "le";
static char const* whlri_s    = "ri";

static char const* whlsel_s   = "sel";
static char const* whlunsel_s = "unsel";

static volatile whls_state_t whls_reg = { 0 };

static void whl_select(const whls_wheel_t whl, const bool sel);

static whls_wheel_t whl_wheel(char const* ws);
static char const* whl_command(char *command, const size_t max_len, char const *argv);

/*************** system registration *******************/

static void whls_svcmain(void);
static void whls_service(void);

static int whls_m(const int argc, const char** argv);

_SHELL_COMMAND(whls, whls_m);

_SERVICE(whl_svc, whls_svcmain);
_SERVICE_INIT(whl_svcinst, whls_service);

/*******************************************************/

static void whls_svcmain(void) { }

static void whls_service(void) {

    whls_reg.whls = 0;

    whl_select(WHL_LEFT, false);
    whl_select(WHL_RIGHT, false);
}

/*
 * Wheels commands examples:
 *    
 *    Left/Right wheel select
 *    
 *    - whls cs:le:0 -> sel left wheel
 *    - whls cs:le:1 -> unsel left wheel
 * 
 *    - whls cs:ri:0 -> sel right wheel
 *    - whls cs:ri:1 -> unsel right wheel
 * 
 *    Left/Right wheel count read
 * 
 *    - whls cnt:le -> read left wheel count
 *    - whls cnt:ri -> read right wheel count
 */
static int whls_m(const int argc, const char** argv) {

    if (argc < 2) {

        _kernel_outString("no wheel command given\n");
        return -1;
    }

    char cmd[4];

    size_t max_len = sizeof(cmd) - 1;
    char const* arg = whl_command(cmd, max_len, argv[1]);

    if (strcmp(cmd, "cs") == 0) {        

        arg = whl_command(cmd, max_len, arg);

        const int sel = ((*arg) - 0x30);

        if (sel > 1) {

            _kernel_outString("invalid sel action\n");
            return -1;
        }

        const whls_wheel_t whl = whl_wheel(cmd);

        char const* whlsel_fmt = "whlcnt %s %s\n";
        char const* select_s = sel ? whlsel_s : whlunsel_s;

        switch (whl) {

            case WHL_LEFT: {

                if (whls_reg.whl.risel) {
                    whl_select(WHL_RIGHT, false);
                }

                whl_select(WHL_LEFT, sel);
                _kernel_outStringFormat(whlsel_fmt, whle_s, select_s);
            } break;

            case WHL_RIGHT: {

                if (whls_reg.whl.lesel) {
                    whl_select(WHL_LEFT, false);
                }
                
                whl_select(WHL_RIGHT, sel);
                _kernel_outStringFormat(whlsel_fmt, whlri_s, select_s);

            } break;
        
            default: {

                _kernel_outString("unknown action\n");
                return -1;
            } break;
        }

        return 0;
    }

    if (strcmp(cmd, "cnt") == 0) {

        whls_wheel_t whl = whl_wheel(arg);

        if (whl == WHL_NOTSET) {

            _kernel_outString("invalid whl\n");
            return -1;
        }

        whl_select(WHL_LEFT, false);
        whl_select(WHL_RIGHT, false);

        whl_select(whl, true);
        _delay_us(10);

        int c = _spi_write(0);        
        _kernel_outStringFormat("whlcnt %d\n", c);

        whl_select(whl, false);
        
        return 0;
    }

    _kernel_outString("unknown command\n");
    return -1;
}

/* 
 * Reads wheel side from the string input
 */
static whls_wheel_t whl_wheel(char const* ws) {

    if (strcmp(ws, whle_s) == 0) {
        return WHL_LEFT;
    }

    if (strcmp(ws, whlri_s) == 0) {
        return WHL_RIGHT;
    }

    return WHL_NOTSET;
}

/*
 * Selects left or right wheel be redy to output its count or deasserts count output.
 * Effectively bringing the output buffer to 'Z' state. Output buffer pulled-up/high
 */
static void whl_select(const whls_wheel_t whl, const bool sel) {    

    bool sel_val = !sel;

    switch (whl) {

        case WHL_LEFT: {

            whls_reg.whl.lesel = sel;
            _gpiob_write(WHLS_LE_CS_PIN, sel_val);
        } break;

        case WHL_RIGHT: {

            whls_reg.whl.risel = sel;
            _gpiob_write(WHLS_RI_CS_PIN, sel_val); 
        } break;
    
        default: 
            break;
    }
}

/*
 * Extracts the next command from a colon-separated argument string.
 * Copies characters up to the next ':' or '\0' into command,
 * null-terminates the extracted command, and returns a pointer
 * to the beginning of the remaining arguments.
 */
static char const* whl_command(char *command, const size_t max_len, char const* argv) {    

    char c;

    size_t l;
    
    char *cmd;
    char const* arg;

    for (cmd = command, arg = (char *) argv, l = 0, c = *arg; 
                c != '\0' && c != ':' && l <= max_len; 
                    arg++, c = *arg, cmd++, l++) { 
        *cmd = c; 
    }

    *cmd = '\0';

    if (c == ':') {
        arg++;
    }

    return arg;
}
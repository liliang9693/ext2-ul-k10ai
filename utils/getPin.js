import { DEVICE_ID } from "./deviceName";

export const getPin = (pin,boardID) => {
    if (boardID === DEVICE_ID.ESP32) {
        switch (pin) {
            case 'P': pin = 27; break;
            case 'Y': pin = 14; break;
            case 'T': pin = 12; break;
            case 'H': pin = 13; break;
            case 'O': pin = 15; break;
            case 'N': pin = 4; break;
            default: pin = pin; break;
        }
    } else if (boardID === DEVICE_ID.ROBOMASTER_TT_ESP32) {
        switch (pin) {
            case 'IO2': pin = 2; break;
            case 'IO4': pin = 4; break;
            case 'IO5': pin = 5; break;
            case 'IO12': pin = 12; break;
            case 'IO13': pin = 13; break;
            case 'IO14': pin = 14; break;
            case 'IO15': pin = 15; break;
            case 'IO21': pin = 21; break;
            case 'IO26': pin = 26; break;
            case 'IO27': pin = 27; break;
            case 'IO34': pin = 34; break;
            default: pin = pin; break;
        }
    } else if (boardID === DEVICE_ID.PICO) {
        switch (pin) {
            case 'GP0': pin = 0; break;
            case 'GP1': pin = 1; break;
            case 'GP2': pin = 2; break;
            case 'GP3': pin = 3; break;
            case 'GP4': pin = 4; break;
            case 'GP5': pin = 5; break;
            case 'GP6': pin = 6; break;
            case 'GP7': pin = 7; break;
            case 'GP8': pin = 8; break;
            case 'GP9': pin = 9; break;
            case 'GP10': pin = 10; break;
            case 'GP11': pin = 11; break;
            case 'GP12': pin = 12; break;
            case 'GP13': pin = 13; break;
            case 'GP14': pin = 14; break;
            case 'GP15': pin = 15; break;
            case 'GP16': pin = 16; break;
            case 'GP17': pin = 17; break;
            case 'GP18': pin = 18; break;
            case 'GP19': pin = 19; break;
            case 'GP20': pin = 20; break;
            case 'GP21': pin = 21; break;
            case 'GP22': pin = 22; break;
            case 'GP23': pin = 23; break;
            case 'GP24': pin = 24; break;
            case 'GP25': pin = 25; break;
            case 'GP26': pin = 26; break;
            case 'GP27': pin = 27; break;
            case 'GP28': pin = 28; break;
            default: pin = pin; break;
        }
    } else if (boardID === DEVICE_ID.ESP32S3BIT) {
        switch (pin) {
            case 'P3': pin = "eP3"; break;
            case 'P4': pin = "eP4"; break;
            case 'P6': pin = "eP6"; break;
            case 'P8': pin = "eP8"; break;
            case 'P9': pin = "eP9"; break;
            case 'P10': pin = "eP10"; break;
            case 'P12': pin = "eP12"; break;
            case 'P13': pin = "eP13"; break;
            case 'P14': pin = "eP14"; break;
            case 'P15': pin = "eP15"; break;
            case 'P2': pin = "eP16"; break;
            default: pin = pin; break;
        }

    } else {
        pin = pin.replace(/P/g, "");
    }
    return pin;
}
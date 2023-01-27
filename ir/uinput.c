/*
 * If not stated otherwise in this file or this component's Licenses.txt file the
 * following copyright and licenses apply:
 *
 * Copyright 2018 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
*/
/* 
 * Reference implementation to dispatch IR events into /dev/uinput
 * May switch to use libevdev in the future.
 */

#include <linux/uinput.h>
#include <linux/input.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "irMgrInternal.h"
#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
  #include "IrInputRemoteKeyCodes_SkyQ.h"
#else
  #include "IrInputRemoteKeyCodes.h"
#endif /*End of _SKQ_KEY_MAP_1_*/

#define UINPUT_SETUP_ID(uidev) \
do {\
    memset(&uidev, 0, sizeof(uidev));\
    snprintf(uidev.name, UINPUT_MAX_NAME_SIZE, "uinput-remote");\
    uidev.id.bustype = BUS_USB;\
    uidev.id.vendor  = 0x1234;\
    uidev.id.product = 0xfedc;\
    uidev.id.version = 1;\
} while(0)

#define UINPUT_SETUP_ID_SKY_KEYSIM(uidev) \
do {\
    memset(&uidev, 0, sizeof(uidev));\
    snprintf(uidev.name, UINPUT_MAX_NAME_SIZE, "key-simulator");\
    uidev.id.bustype = BUS_USB;\
    uidev.id.vendor  = 0xbeef;\
    uidev.id.product = 0xfedc;\
    uidev.id.version = 1;\
} while(0)


#ifdef __cplusplus
extern "C" { 
#endif
static int devFd = -1;
static uint32_t getKeyCode(uint32_t keycode, uint32_t *uCode, uint32_t *uModi)
{
    unsigned char i;

    printf("%s %d uinput received Key code %d 0x%x \r\n", __FUNCTION__, __LINE__, keycode, keycode);
    for (i=0; i < (sizeof(kcodesMap_IARM2Linux)/sizeof(kcodesMap_IARM2Linux[0])); i++)
    {   
        if (kcodesMap_IARM2Linux[i].iCode == keycode)
        {   
            *uCode = kcodesMap_IARM2Linux[i].uCode;
            *uModi = kcodesMap_IARM2Linux[i].uModi;
            return kcodesMap_IARM2Linux[i].uCode;
        }   
    }   

    printf("UNrecognized Key code %d \r\n", keycode);
    return KED_UNDEFINEDKEY;
}


static uint32_t getKeyValue(uint32_t keyType)
{
    switch (keyType) 
    {
        case KET_KEYDOWN:
            return 1;
        case KET_KEYUP:
            return 0;
        case KET_KEYREPEAT:
            return 2;
        default:
            printf("UNrecognized Key type %d \r\n", keyType);
    }

    return 0;
}

#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
//Scancode Mapping
typedef struct {
        int iKeyCode;
    int iScanCode;
} Sky_keycodeMap;
static Sky_keycodeMap kSkyKeycodeMapTable [] =
{
        {KED_TVPOWER, 0x0C},
        {KED_MENU, 0xCC},
        {KED_GUIDE, 0xCC},
        {KED_STAR, 0x80},

        {KED_DIGIT1, 0x01},
        {KED_DIGIT2, 0x02},
        {KED_DIGIT3, 0x03},
        {KED_DIGIT4, 0x04},
        {KED_DIGIT5, 0x05},
        {KED_DIGIT6, 0x06},
        {KED_DIGIT7, 0x07},
        {KED_DIGIT8, 0x08},
        {KED_DIGIT9, 0x09},
        {KED_DIGIT0, 0x00},

        {KED_ARROWUP, 0x58},
        {KED_CHANNELUP, 0x58},
        {KED_ARROWDOWN, 0x59},
        {KED_CHANNELDOWN, 0x59},
        {KED_ARROWLEFT, 0x5A},
        {KED_ARROWRIGHT, 0x5B},
        {KED_SELECT, 0x5C},

        {KED_MUTE, 0x0D},
        {KED_VOLUMEUP, 0x10},
        {KED_VOLUMEDOWN, 0x11},
        {KED_PAGEUP, 0x20},
        {KED_PAGEDOWN, 0x21},

        {KED_PLAY, 0x3E},
        {KED_PAUSE, 0x3E},
        {KED_FASTFORWARD, 0x28},
        {KED_REWIND, 0x3D},

        {KED_EXIT, 0x83},
        {KED_SEARCH, 0x7E},
        {KED_RECORD, 0x40},

        {KED_INFO, 0xCB},

        {KED_KEYC, 0x6D},
        {KED_KEYD, 0x6E},
        {KED_KEYA, 0x6F},
        {KED_KEYB, 0x70},

        {KED_PERIOD, 0xF5},
        {KED_ONDEMAND, 0xF5},
        {KED_HELP, 0x81},

        {KED_INPUTKEY, 0x29},
        {KED_POUND, 0x47}
};

static int getScanCode(int keycode, int *uScanCode)
{
    unsigned char i;

    for (i=0; i < (sizeof(kSkyKeycodeMapTable)/sizeof(kSkyKeycodeMapTable[0])); i++)
    {
        if (kSkyKeycodeMapTable[i].iKeyCode == keycode)
        {
            *uScanCode = kSkyKeycodeMapTable[i].iScanCode;
            return kSkyKeycodeMapTable[i].iScanCode;
        }
    }

    printf("UNrecognized Key code %d \r\n", keycode);
    return KED_UNDEFINEDKEY;
}
#endif

#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
static void udispatcher_internal(int scancode, int code, int value)
{
    int ret = -1;
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    gettimeofday(&ev.time, NULL);
    ev.type = EV_MSC;
    ev.code = MSC_SCAN;
    ev.value = scancode;
    ret = write(devFd, &ev, sizeof(ev));

    if (ret == sizeof(ev)) {
        ev.type = EV_KEY;
        ev.code = code;
        ev.value = value;
        ret = write(devFd, &ev, sizeof(ev));

        if (ret == sizeof(ev)) {
            /* reuse same timestamp */
            ev.type = EV_SYN;
            ev.code = SYN_REPORT;
            ev.value = 0;
            ret = write(devFd, &ev, sizeof(ev));
        }
        else {
            perror("uinput write key failed\r\n");
            UINPUT_term();
        }
    }
    else
    {
        perror("uinput write key failed\r\n");
        UINPUT_term();
    }
}
#else
static void udispatcher_internal(int code, int value)
{
    int ret = -1;
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    gettimeofday(&ev.time, NULL);
    ev.type = EV_KEY;
    ev.code = code;
    ev.value = value;
    ret = write(devFd, &ev, sizeof(ev));
    if (ret == sizeof(ev)) {
        /* reuse same timestamp */
        ev.type = EV_SYN;
        ev.code = SYN_REPORT;
        ev.value = 0;
        ret = write(devFd, &ev, sizeof(ev));
    }
    else {
        perror("uinput write key failed\r\n");
        UINPUT_term();
    }
}


#endif /*End of _SKQ_KEY_MAP_1_*/

static void udispatcher (int keyCode, int keyType, int source)
{
    printf("%s %d uinput received Key code= %d 0x%x  keyType= %d 0x%x \r\n", __FUNCTION__, __LINE__, keyCode, keyCode, keyType, keyType);
    if (devFd >= 0) {
        static const char * type2str[] = {"KEY_UP", "KEY_DOWN", "KEY_REPEAT"};
        uint32_t uCode = _KEY_INVALID;
        uint32_t uModi = _KEY_INVALID;
        uint32_t value = 0;

        getKeyCode(keyCode, &uCode, &uModi);
        value = getKeyValue(keyType);
        printf("IR-Keyboard Regular Key: IR=%x key=%x Modifier=%x val=%x [%s]\r\n", keyCode, uCode, uModi, value, type2str[value]);
        /*
         *  Send Modifier KEY_DOWN and KEY_UP event
         *  along with keycode's DOWN and UP event.
         *
         *  Do not send Modifier on REPEAT event.
         */
#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
        int uScanCode = KED_UNDEFINEDKEY;
        getScanCode (keyCode, &uScanCode);
        if ((keyType == KET_KEYDOWN)) {
            if (uModi != _KEY_INVALID) {
                udispatcher_internal(uScanCode,uModi, value);
            }
        }
        udispatcher_internal(uScanCode,(int)uCode, (int)value);
        if ((keyType == KET_KEYUP)) {
            if (uModi != _KEY_INVALID) {
                udispatcher_internal(uScanCode,uModi, value);
            }
        }
#else

        if ((keyType == KET_KEYDOWN)) {
            if (uModi != _KEY_INVALID) {
                udispatcher_internal(uModi, value);
            }
        }
        udispatcher_internal((int)uCode, (int)value);
        if ((keyType == KET_KEYUP)) {
            if (uModi != _KEY_INVALID) {
                udispatcher_internal(uModi, value);
            }
        }
#endif
    }
}


int UINPUT_init()
{
#ifndef UINPUT_VERSION
#define UINPUT_VERSION (0)
#endif

    int fd = -1;
    int ret = -1;
    fd = open("/dev/uinput", O_WRONLY|O_SYNC);
    if (fd >= 0) {
        printf("Linux uinput version [%d] is built-in with kernel\r\n", UINPUT_VERSION);
        /* Fist setup input capabilities*/
        {
            //Add event types
            ret = ioctl(fd, UI_SET_EVBIT, EV_KEY);
            ret = ioctl(fd, UI_SET_EVBIT, EV_SYN);
#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
            ret = ioctl(fd, UI_SET_EVBIT, EV_MSC);
            ret = ioctl(fd, UI_SET_MSCBIT, MSC_SCAN);
#endif /*End of _SKQ_KEY_MAP_1_*/
        }

        if (ret == 0)
        {
            //Add keycodes 
            for (size_t i = 0; i < sizeof(kcodesMap_IARM2Linux)/sizeof(kcodesMap_IARM2Linux[0]); i++) {
                ret = ioctl(fd, UI_SET_KEYBIT, kcodesMap_IARM2Linux[i].uCode);
                if (kcodesMap_IARM2Linux[i].uModi != _KEY_INVALID) {
                    ret = ioctl(fd, UI_SET_KEYBIT, kcodesMap_IARM2Linux[i].uModi);
                }
            }
        }
        /* Then setup input id*/
#if defined UINPUT_VERSION && (UINPUT_VERSION >= 5)
        if (ret == 0)
        {
            struct uinput_setup usetup;
#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
                UINPUT_SETUP_ID_SKY_KEYSIM(usetup);
#else
                UINPUT_SETUP_ID(usetup);
#endif /*End of _SKQ_KEY_MAP_1_*/
            ret = ioctl(fd, UI_DEV_SETUP, &usetup);
        }
#else
        if (ret == 0)
        {
            /* Legacy uinput appraoch */
            struct uinput_user_dev uidev;
#if defined _SKQ_KEY_MAP_1_ || defined PLATCO_REMOTE_SUPPORT
                UINPUT_SETUP_ID_SKY_KEYSIM(uidev);
#else
                UINPUT_SETUP_ID(uidev);
#endif /*End of _SKQ_KEY_MAP_1_*/
            ret = write(fd, &uidev, sizeof(uidev));
            printf("write uinput_user_dev return %d vs %d\r\n", ret, sizeof(uidev));
            ret = ((ret == sizeof(uidev)) ? 0 :  -1);
        }
#endif
        /* Now setup complete, create the device*/
        if (ret == 0)
        {
            ret = ioctl(fd, UI_DEV_CREATE, 0);
        }

        if (ret != 0)
        {
            perror("uinput setup failed\r\n");
            if (fd >= 0) {
                ret = ioctl(fd, UI_DEV_DESTROY, 0);
                close(fd);
            }
            fd = -1;
        }
        else {
        }
    }
    else {
        printf("Linux uinput is not built-in with kernel\r\n");
    }

    devFd = fd;
    return 0;
}

uinput_dispatcher_t UINPUT_GetDispatcher(void)
{
    if (devFd >= 0) return udispatcher;
    else return NULL;
}

int UINPUT_term()
{
    if (devFd >= 0) 
    {
        ioctl(devFd, UI_DEV_DESTROY);
        close(devFd);
    }

    devFd = -1;
    return 0;
}
#ifdef __cplusplus
}
#endif

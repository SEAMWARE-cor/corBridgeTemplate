#ifndef TEST_TMPLTEST_H_
#define TEST_TMPLTEST_H_

//
// FILE            tmplTest.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// What the unit tests share: the plugin registered as the broker does it, and a device - the directory the transport polls
//
#include "corBase/corUnitTest.h"                      // COR_TEST, COR_CHECK*
#include "corBridge/BridgeDriver.h"                   // BridgeDriver
#include "corBridge/bridgeTestBroker.h"               // testBroker, testBrokerSaid, testBrokerAwait

extern char          deviceDir[];                     // a new directory, once deviceMake is called
extern BridgeDriver  driver;                          // the plugin's, once driverStart is called

extern void        deviceMake(void);
extern const char* devicePath(const char* endpoint);
extern void        deviceWrite(const char* endpoint, const char* content);
extern const char* deviceRead(const char* endpoint);  // "": not there
extern void        deviceEnd(void);                   // the directory and what is in it, gone

extern int         driverStart(const char* config);   // bridgeRegister, and init with a file that holds config (%s: deviceDir)

#endif  // TEST_TMPLTEST_H_

//
// FILE            tmplRegisterTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The seam: the plugin registered, started, given Channels and stopped as the broker does it
//
#include <stdio.h>                                    // FILE

#include "mocks.h"                                    // mallocMock, strdupMock, freadMock
#include "tmplTest.h"                                 // driver, driverStart, device*

extern void bridgeRegister(BridgeDriver* driverP);

#define CONFIG "{ \"tmpl\": { \"server\": { \"dir\": \"%s\", \"pollMs\": 10 } } }"



COR_TEST(registerFillsWhatTheBrokerHas)
{
  BridgeDriver old = { 0 };

  bridgeRegister(&old);                               // a broker from before the handshake: no channelAddInfo slot
  COR_CHECK_STR(old.alias, "tmpl");
  COR_CHECK(old.channelAddInfo == NULL);
  COR_CHECK(old.channelAdd != NULL);
  COR_CHECK_INT(old.abiVersion, BRIDGE_ABI_VERSION);
  COR_CHECK_STR(old.versionInfo(), "tmpl 0.1.0 (file transport)");

  BridgeDriver current = { .abiVersion = BRIDGE_ABI_VERSION };
  bridgeRegister(&current);
  COR_CHECK(current.channelAddInfo != NULL);
}



COR_TEST(aValueInAndAValueOut)
{
  deviceMake();
  COR_CHECK_INT(driverStart(CONFIG), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAdd("level", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAddInfo("state", BridgeChannelTopic, BridgeDirectionBoth, "[{\"key\":\"FORMAT\",\"value\":\"text\"}]"), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAddInfo("json", BridgeChannelTopic, BridgeDirectionBoth, "[{\"key\":\"format\",\"value\":\"json\"}]"), BRIDGE_OK);

  deviceWrite("level", "42.5");
  COR_CHECK(testBrokerAwait("sampleIn tmpl level 42.5 ", 2000));
  deviceWrite("state", "on");
  COR_CHECK(testBrokerAwait("sampleIn tmpl state \"on\" ", 2000));

  COR_CHECK_INT(driver.publish("json", "{\"a\":1}"), BRIDGE_OK);
  COR_CHECK_STR(deviceRead("json"), "{\"a\":1}\n");
  COR_CHECK_INT(driver.channelDel("json"), BRIDGE_OK);
  COR_CHECK_INT(driver.publish("json", "2"), BRIDGE_NOT_FOUND);

  testBrokerAnswer = BRIDGE_BAD_INPUT;                // the broker does not take it: a warning, no more
  deviceWrite("level", "not json");
  COR_CHECK(testBrokerAwait("sampleIn tmpl level not json ", 2000));
  testBrokerAnswer = BRIDGE_NOT_FOUND;
  deviceWrite("level", "1");
  COR_CHECK(testBrokerAwait("sampleIn tmpl level 1 ", 2000));

  driver.close();
  deviceEnd();
}



COR_TEST(aRefusedChannelSaysWhy)
{
  deviceMake();
  COR_CHECK_INT(driverStart(CONFIG), BRIDGE_OK);

  COR_CHECK_INT(driver.channelAdd("s", BridgeChannelService, BridgeDirectionOut), BRIDGE_UNSUPPORTED);
  COR_CHECK_INT(driver.channelAdd("../x", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAddInfo("i", BridgeChannelTopic, BridgeDirectionIn, "{}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAddInfo("k", BridgeChannelTopic, BridgeDirectionIn, "[{\"key\":\"qos\",\"value\":\"1\"}]"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAddInfo("n", BridgeChannelTopic, BridgeDirectionIn, "[{\"key\":1,\"value\":2}]"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAddInfo("m", BridgeChannelTopic, BridgeDirectionIn, "[{\"x\":1}]"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelAddInfo("v", BridgeChannelTopic, BridgeDirectionIn, "[{\"key\":\"format\",\"value\":\"xml\"}]"), BRIDGE_BAD_INPUT);

  COR_CHECK_STR(testBrokerSaid(), "channelStatusIn tmpl s 1 this bridge carries topics only\n"
                                  "channelStatusIn tmpl ../x 1 not an endpoint of this transport - a relative file path, no '..'\n"
                                  "channelStatusIn tmpl i 1 channelInfo is not an array of {key, value}\n"
                                  "channelStatusIn tmpl k 1 unknown channelInfo key ('format' is the one there is)\n"
                                  "channelStatusIn tmpl n 1 unknown channelInfo key ('format' is the one there is)\n"
                                  "channelStatusIn tmpl m 1 unknown channelInfo key ('format' is the one there is)\n"
                                  "channelStatusIn tmpl v 1 format must be 'json' or 'text'\n");

  testBrokerForget();
  testBroker.abiVersion = 11;                         // a broker with no channelStatusIn: the log has the reason
  COR_CHECK_INT(driver.channelAdd("s", BridgeChannelService, BridgeDirectionOut), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "");

  driver.close();
  deviceEnd();
}



static void* noMemory(size_t size)
{
  (void) size;
  return NULL;
}

static char* noCopy(const char* s)
{
  (void) s;
  return NULL;
}

static size_t halfRead(void* buf, size_t size, size_t n, FILE* fP)
{
  (void) buf;
  (void) size;
  (void) fP;
  return n / 2;
}

COR_TEST(aConfigurationThatCannotBeUsed)
{
  deviceMake();
  COR_CHECK_INT(driverStart("{}"), BRIDGE_ERR);
  COR_CHECK_INT(driverStart("{ \"tmpl\": {} }"), BRIDGE_ERR);
  COR_CHECK_INT(driver.init(NULL, &testBroker), BRIDGE_ERR);
  COR_CHECK_INT(driver.init("/no/such/file", &testBroker), BRIDGE_ERR);

  freadMock = halfRead;
  COR_CHECK_INT(driverStart(CONFIG), BRIDGE_ERR);
  freadMock = NULL;

  COR_CHECK_INT(driverStart(CONFIG), BRIDGE_OK);
  strdupMock = noCopy;                                // channelInfo needs a copy
  COR_CHECK_INT(driver.channelAddInfo("a", BridgeChannelTopic, BridgeDirectionIn, "[]"), BRIDGE_ERR);
  COR_CHECK_STR(testBrokerSaid(), "channelStatusIn tmpl a 1 out of memory\n");
  strdupMock = NULL;
  driver.close();

  mallocMock = noMemory;
  COR_CHECK_INT(driver.init(devicePath("bridges.json"), &testBroker), BRIDGE_ERR);
  mallocMock = NULL;
  deviceEnd();
}

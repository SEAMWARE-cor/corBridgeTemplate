//
// FILE            tmplTransportTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The transport: files polled, reported and written - and what it refuses
//
#include <string.h>                                   // memset, strlen
#include <sys/stat.h>                                 // mkdir, chmod

#include "corTree/CorNode.h"                          // CorNode

#include "../../src/tmplTransport.h"                  // tmplTransport*
#include "mocks.h"                                    // strdupMock, pthread_createMock
#include "tmplTest.h"                                 // device*



// -----------------------------------------------------------------------------
//
// The transport alone: opened with a "server" of its own, what it receives handed to testBroker
//
static void receive(const char* endpoint, const char* json, int64_t timeNs)
{
  testBroker.sampleIn("tmpl", endpoint, json, (timeNs > 0) ? 1 : 0);
}

static int transportOpen(const char* dir, CorValueType pollType, long long pollMs)
{
  static CorNode server, dirNode, pollNode;

  memset(&server,   0, sizeof(server));
  memset(&dirNode,  0, sizeof(dirNode));
  memset(&pollNode, 0, sizeof(pollNode));

  dirNode.name     = "dir";
  dirNode.type     = CorString;
  dirNode.value.s  = (char*) dir;
  pollNode.name    = "pollMs";
  pollNode.type    = pollType;
  pollNode.value.i = pollMs;
  dirNode.next     = &pollNode;
  server.type      = CorObject;
  server.value.head = &dirNode;

  return tmplTransportOpen(&server, receive);
}



COR_TEST(serverIsChecked)
{
  static CorNode empty;
  empty.type = CorObject;

  COR_CHECK_INT(tmplTransportOpen(NULL, receive), BRIDGE_ERR);
  COR_CHECK_INT(tmplTransportOpen(&empty, receive), BRIDGE_ERR);
  COR_CHECK_INT(transportOpen("relative/dir", CorInt, 100), BRIDGE_ERR);
  COR_CHECK_INT(transportOpen("/tmp", CorBoolean, 1), BRIDGE_ERR);
  COR_CHECK_INT(transportOpen("/tmp", CorInt, 9), BRIDGE_ERR);
  COR_CHECK_INT(transportOpen("/tmp", CorInt, 3600001), BRIDGE_ERR);
  tmplTransportClose();                               // never opened: nothing to stop
}



COR_TEST(aChangedFileIsReportedOnce)
{
  const char* why = NULL;

  deviceMake();
  mkdir(devicePath("tank"), 0755);
  deviceWrite("tank/old", "1");
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 10), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("tank/old",   BridgeDirectionIn,   false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("tank/level", BridgeDirectionBoth, false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("tank/out",   BridgeDirectionOut,  false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("tank/level", BridgeDirectionBoth, false, &why), BRIDGE_OK);   // carried already

  deviceWrite("tank/out", "7");                       // an outbound endpoint is not read
  deviceWrite("tank/level", " \t\r\n");                // nothing but space: no value
  deviceWrite("tank/level", "42.5 \t\r\n");
  COR_CHECK(testBrokerAwait("sampleIn tmpl tank/level 42.5 1\n", 2000));
  deviceWrite("tank/level", "43");
  COR_CHECK(testBrokerAwait("sampleIn tmpl tank/level 43 1\n", 2000));

  tmplTransportClose();
  COR_CHECK_STR(testBrokerSaid(), "sampleIn tmpl tank/level 42.5 1\nsampleIn tmpl tank/level 43 1\n");
  deviceEnd();
}



COR_TEST(aTextValueIsAJsonString)
{
  const char* why = NULL;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 10), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("state", BridgeDirectionIn, true, &why), BRIDGE_OK);
  deviceWrite("state", "a \"b\" \\ c\nd\te\x01" "f");
  COR_CHECK(testBrokerAwait("sampleIn tmpl state \"a \\\"b\\\" \\\\ c\\nd\\te\\u0001f\" 1\n", 2000));
  tmplTransportClose();
  deviceEnd();
}



COR_TEST(aSentValueDoesNotComeBack)
{
  const char* why = NULL;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 10), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("setpoint", BridgeDirectionBoth, false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("in",       BridgeDirectionIn,   false, &why), BRIDGE_OK);

  COR_CHECK_INT(tmplTransportSend("setpoint", "70"), BRIDGE_OK);
  COR_CHECK_STR(deviceRead("setpoint"), "70\n");
  COR_CHECK_INT(tmplTransportSend("in",      "1"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(tmplTransportSend("nowhere", "1"), BRIDGE_NOT_FOUND);

  deviceWrite("in", "2");                             // seen by a poll that saw setpoint too
  COR_CHECK(testBrokerAwait("sampleIn tmpl in 2 1\n", 2000));
  tmplTransportClose();
  COR_CHECK_STR(testBrokerSaid(), "sampleIn tmpl in 2 1\n");
  deviceEnd();
}



COR_TEST(aValueThatCannotBeWritten)
{
  const char* why = NULL;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 10), BRIDGE_OK);

  mkdir(devicePath("dir"), 0755);                     // the endpoint is a directory: the rename fails
  COR_CHECK_INT(tmplTransportEndpointAdd("dir", BridgeDirectionOut, false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportSend("dir", "1"), BRIDGE_ERR);
  COR_CHECK_STR(deviceRead("dir.tmp"), "");           // and nothing is left

  deviceWrite("file", "x");                           // a directory above the endpoint is a file: it cannot be opened
  COR_CHECK_INT(tmplTransportEndpointAdd("file/below/it", BridgeDirectionOut, false, &why), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportSend("file/below/it", "1"), BRIDGE_ERR);

  tmplTransportClose();
  deviceEnd();
}



COR_TEST(endpointsAreChecked)
{
  const char* bad[] = { "", "/etc/passwd", "../escape", "a/../../b", "a b", "a\nb" };
  char        name[4200];
  const char* why;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 1000), BRIDGE_OK);

  for (int ix = 0; ix < (int) (sizeof(bad) / sizeof(bad[0])); ix++)
  {
    why = NULL;
    COR_CHECK_INT(tmplTransportEndpointAdd(bad[ix], BridgeDirectionIn, false, &why), BRIDGE_BAD_INPUT);
    COR_CHECK_STR(why, "not an endpoint of this transport - a relative file path, no '..'");
  }

  memset(name, 'a', sizeof(name) - 1);
  name[sizeof(name) - 1] = 0;
  COR_CHECK_INT(tmplTransportEndpointAdd(name, BridgeDirectionIn, false, &why), BRIDGE_BAD_INPUT);
  COR_CHECK_STR(why, "the path is too long");

  for (int ix = 0; ix < 64; ix++)
  {
    snprintf(name, sizeof(name), "e%d", ix);
    COR_CHECK_INT(tmplTransportEndpointAdd(name, BridgeDirectionOut, false, &why), BRIDGE_OK);
  }
  COR_CHECK_INT(tmplTransportEndpointAdd("one-too-many", BridgeDirectionOut, false, &why), BRIDGE_ERR);
  COR_CHECK_STR(why, "no room for another endpoint");

  COR_CHECK_INT(tmplTransportEndpointDel("e7"), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointDel("e7"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(tmplTransportSend("e7", "1"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(tmplTransportEndpointAdd("one-too-many", BridgeDirectionOut, false, &why), BRIDGE_OK);   // in its place

  tmplTransportClose();
  deviceEnd();
}



static int noThread(pthread_t* tidP, const pthread_attr_t* attrP, void* (*func)(void*), void* arg)
{
  (void) tidP;
  (void) attrP;
  (void) func;
  (void) arg;
  return 11;
}

COR_TEST(noPollThread)
{
  pthread_createMock = noThread;
  COR_CHECK_INT(transportOpen("/tmp", CorInt, 1000), BRIDGE_ERR);
  tmplTransportClose();                               // no thread to join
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

COR_TEST(noMemoryForAnEndpoint)
{
  const char* why = NULL;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 1000), BRIDGE_OK);
  strdupMock = noCopy;
  COR_CHECK_INT(tmplTransportEndpointAdd("a", BridgeDirectionBoth, false, &why), BRIDGE_ERR);
  COR_CHECK_STR(why, "out of memory");
  strdupMock = NULL;
  COR_CHECK_INT(tmplTransportSend("a", "1"), BRIDGE_NOT_FOUND);
  tmplTransportClose();
  deviceEnd();
}

static void* noMemoryForTheJson(size_t size)
{
  return (size == 2 * 6 + 3) ? NULL : __real_malloc(size);   // "on", as a JSON string
}

COR_TEST(noMemoryForAValue)
{
  const char* why = NULL;

  deviceMake();
  COR_CHECK_INT(transportOpen(deviceDir, CorInt, 10), BRIDGE_OK);
  COR_CHECK_INT(tmplTransportEndpointAdd("state", BridgeDirectionIn, true, &why), BRIDGE_OK);

  mallocMock = noMemory;
  deviceWrite("state", "on");
  COR_CHECK(testBrokerAwait("sampleIn", 100) == false);
  mallocMock = noMemoryForTheJson;
  COR_CHECK(testBrokerAwait("sampleIn", 100) == false);
  mallocMock = NULL;
  COR_CHECK(testBrokerAwait("sampleIn tmpl state \"on\" 1\n", 2000));   // the next poll has it

  strdupMock = noCopy;                                // the value read, but no copy of its endpoint
  deviceWrite("state", "off");
  COR_CHECK(testBrokerAwait("off", 100) == false);
  strdupMock = NULL;
  COR_CHECK(testBrokerAwait("sampleIn tmpl state \"off\" 1\n", 2000));  // not lost

  tmplTransportClose();
  deviceEnd();
}

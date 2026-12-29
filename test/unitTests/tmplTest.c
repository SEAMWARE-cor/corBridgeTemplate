//
// FILE            tmplTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#define _GNU_SOURCE                                   // nftw
#include <ftw.h>                                      // nftw
#include <stdio.h>                                    // snprintf, fopen, fprintf, fread, remove
#include <stdlib.h>                                   // mkdtemp
#include <string.h>                                   // strcpy

#include "tmplTest.h"                                 // Own interface

extern void bridgeRegister(BridgeDriver* driverP);

char          deviceDir[64];
BridgeDriver  driver;



void deviceMake(void)
{
  strcpy(deviceDir, "/tmp/tmplTestXXXXXX");
  COR_CHECK(mkdtemp(deviceDir) != NULL);
}



const char* devicePath(const char* endpoint)
{
  static char path[512];

  snprintf(path, sizeof(path), "%s/%s", deviceDir, endpoint);
  return path;
}



void deviceWrite(const char* endpoint, const char* content)
{
  char path[512];
  char newPath[520];

  snprintf(path,    sizeof(path),    "%s", devicePath(endpoint));
  snprintf(newPath, sizeof(newPath), "%s.new", path);

  FILE* fP = fopen(newPath, "w");
  COR_CHECK(fP != NULL);
  fprintf(fP, "%s", content);
  fclose(fP);
  COR_CHECK_INT(rename(newPath, path), 0);
}



const char* deviceRead(const char* endpoint)
{
  static char buf[1024];
  FILE*       fP = fopen(devicePath(endpoint), "r");

  if (fP == NULL)
    return "";

  buf[fread(buf, 1, sizeof(buf) - 1, fP)] = 0;
  fclose(fP);
  return buf;
}



static int removeOne(const char* path, const struct stat* statP, int type, struct FTW* ftwP)
{
  (void) statP;
  (void) type;
  (void) ftwP;
  return remove(path);
}

void deviceEnd(void)
{
  if (strncmp(deviceDir, "/tmp/tmplTest", 13) == 0)
    nftw(deviceDir, removeOne, 8, FTW_DEPTH | FTW_PHYS);
}



int driverStart(const char* config)
{
  char file[128];

  snprintf(file, sizeof(file), "%s/bridges.json", deviceDir);

  FILE* fP = fopen(file, "w");
  fprintf(fP, config, deviceDir);
  fclose(fP);

  driver            = (BridgeDriver) { 0 };
  driver.abiVersion = BRIDGE_ABI_VERSION;
  bridgeRegister(&driver);

  return driver.init(file, &testBroker);
}

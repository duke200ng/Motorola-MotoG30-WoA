#pragma once
#define G30GPU_VERSION   1
#define G30GPU_LEVELS    6
#define G30GPU_SENSORS   16
#define G30GPU_SENSOR    15

typedef struct {
  unsigned int Version;
  unsigned int Mhz[G30GPU_LEVELS];
  unsigned int Allowed;
  unsigned int WantedMhz;
  unsigned int CurrentMhz;
  unsigned int Limited;
  unsigned int TempValid;
  int          Temp[G30GPU_SENSORS];
  unsigned int SpeedBin;
  unsigned int Switches;
  unsigned int LastError;
  unsigned int Rcg, Pll0Mode, Pll1Mode;
} G30GPU_STATE;

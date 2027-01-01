#pragma once
#define G30GPU_VERSION   1
#define G30GPU_LEVELS    6
#define G30GPU_SENSORS   16
#define G30GPU_SENSOR    15
#define IOCTL_G30GPU_GET CTL_CODE (FILE_DEVICE_UNKNOWN, 0x900, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_G30GPU_SET CTL_CODE (FILE_DEVICE_UNKNOWN, 0x901, METHOD_BUFFERED, FILE_WRITE_ACCESS)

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

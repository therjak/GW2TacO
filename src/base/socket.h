#pragma once

#ifdef _WIN32
#include <BaseTsd.h>
typedef UINT_PTR SOCKET;
#else
#include "src/base/win_compat.h"
typedef int SOCKET;
#endif

#include <cstdint>
#include <string>
#include <string_view>

class CSocket {
 public:
  CSocket();
  CSocket(const CSocket&) = delete;
  virtual ~CSocket();

  virtual int32_t Connect(std::string_view Server, const uint32_t Port);
  int32_t ReadFull(void* lpBuf, uint32_t nCount);
  uint8_t ReadByte();
  bool Write(std::string_view data);

  virtual int32_t Close();

  // returns the currently available bytes in the socket
  [[nodiscard]] int64_t GetLength() const;
  [[nodiscard]] int64_t GetOffset() const;  // is always 0

  std::string ReadLine();

  bool Peek(void* lpBuf, uint32_t nCount);

  bool IsConnected();

  const bool operator==(const CSocket& b);

 protected:
  int64_t LastActivity;
  SOCKET Socket;

  int32_t ReadStream(void* lpBuf, uint32_t nCount);
  int32_t WriteStream(std::string_view);
  static uint32_t Resolve(std::string_view Address);
};

int32_t InitWinsock();
void DeinitWinsock();

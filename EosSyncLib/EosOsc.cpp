// Copyright (c) 2015 Electronic Theatre Controls, Inc., http://www.etcconnect.com
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#include "EosOsc.h"
#include "EosTcp.h"
#include "EosLog.h"
#include "EosTimer.h"

////////////////////////////////////////////////////////////////////////////////

EosOsc::sCommand::sCommand()
  : args(0)
  , argCount(0)
  , buf(0)
{
}

////////////////////////////////////////////////////////////////////////////////

EosOsc::sCommand::~sCommand()
{
  clear();
}

////////////////////////////////////////////////////////////////////////////////

void EosOsc::sCommand::clear()
{
  if (args)
  {
    delete[] args;
    args = 0;
  }

  if (buf)
  {
    delete[] buf;
    buf = 0;
  }

  argCount = 0;
  path.clear();
}

////////////////////////////////////////////////////////////////////////////////

EosOsc::EosOsc(EosLog& log)
  : m_pLog(&log)
  , m_RecvStream(OSCStream::FRAME_MODE_1_1)
{
  m_Parser.SetRoot(new OSCMethod());
}

////////////////////////////////////////////////////////////////////////////////

EosOsc::~EosOsc()
{
  for (Q::const_iterator i = m_Q.begin(); i != m_Q.end(); i++)
    delete[] i->data;
  m_Q.clear();
}

////////////////////////////////////////////////////////////////////////////////

bool EosOsc::Send(EosTcp& tcp, const OSCPacketWriter& packet, bool immediate)
{
  bool success = false;

  size_t len;
  char* buf = packet.Create(len);
  if (buf)
  {
    if (immediate)
    {
      if (SendPacket(tcp, buf, len))
        success = true;
    }
    else
    {
      m_Q.push_back(sQueuedPacket(buf, len));
      success = true;
    }
  }
  else
    m_pLog->AddError("OSC packet creation failed");

  return success;
}

////////////////////////////////////////////////////////////////////////////////

void EosOsc::Recv(EosTcp& tcp, unsigned int timeoutMS, CMD_Q& cmdQ)
{
  size_t size;
  const char* buf = tcp.Recv(*m_pLog, timeoutMS, size);

  m_RecvStream.Add(buf, size);

  for (;;)
  {
    char* packet = m_RecvStream.GetNextFrame(size);
    if (!packet)
      break;

    m_LogPrefix = "RECV ";
    m_Parser.PrintPacket(*this, packet, size);
    m_LogPrefix.clear();

    sCommand* cmd = new sCommand;

    cmd->buf = new char[size];
    memcpy(cmd->buf, packet, size);

    // find osc path null terminator
    for (int32_t i = 0; i < size; i++)
    {
      if (cmd->buf[i] == 0)
      {
        cmd->path = cmd->buf;
        cmd->argCount = 0xffffffff;
        cmd->args = OSCArgument::GetArgs(cmd->buf, static_cast<size_t>(size), cmd->argCount);
        break;
      }
    }

    cmdQ.push(cmd);

    delete[] packet;
  }
}

////////////////////////////////////////////////////////////////////////////////

void EosOsc::Tick(EosTcp& tcp)
{
  if (!m_Q.empty())
  {
    sQueuedPacket& packet = m_Q.front();
    SendPacket(tcp, packet.data, packet.size);
    m_Q.erase(m_Q.begin());
  }
}

////////////////////////////////////////////////////////////////////////////////

bool EosOsc::SendPacket(EosTcp& tcp, char* data, size_t size)
{
  if (!data || size == 0)
    return false;

  size_t frameSize = size;  // in: packet size, out: framed size
  char* packet = OSCStream::CreateFrame_Mode_1_1(data, frameSize);
  if (!packet)
  {
    delete[] data;
    return false;
  }

  if (!tcp.Send(*m_pLog, packet, frameSize))
  {
    delete[] packet;
    delete[] data;
    return false;
  }

  m_LogPrefix = "SEND ";
  m_Parser.PrintPacket(*this, data, size);
  m_LogPrefix.clear();

  delete[] packet;
  delete[] data;

  return true;
}

////////////////////////////////////////////////////////////////////////////////

void EosOsc::OSCParserClient_Log(const std::string& message)
{
  m_pLog->AddDebug(m_LogPrefix + message);
}

////////////////////////////////////////////////////////////////////////////////

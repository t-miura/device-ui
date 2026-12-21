#pragma once

#include "comms/IClientBase.h"

class SharedQueue;

/**
 * @brief Client implementation to receive packets from and
 *        send packets to the shared queue
 *
 */
class PacketClient : public IClientBase
{
  public:
    using RxTimeResolver = uint32_t (*)(const meshtastic_MeshPacket &);
    explicit PacketClient(RxTimeResolver rxTimeResolver = nullptr);
    void init(void) override;
    bool connect(void) override;
    bool disconnect(void) override;
    bool isConnected(void) override;
    bool isStandalone(void) override;
    bool send(meshtastic_ToRadio &&to) override;
    meshtastic_FromRadio receive(void) override;
    uint32_t resolvePacketRxTime(const meshtastic_MeshPacket &packet) const override;

    virtual bool hasData() const;
    virtual bool available() const;

    void task_handler(void) override {};
    void setNotifyCallback(NotifyCallback notifyConnectionStatus) override {};
    virtual ~PacketClient() = default;

  protected:
    virtual int connect(SharedQueue *_queue);

  private:
    volatile bool is_connected = false;
    SharedQueue *queue;
    RxTimeResolver rxTimeResolver;
};

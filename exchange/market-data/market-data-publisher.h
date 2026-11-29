#pragma once
#include <functional>
#include <exchange/market-data/market-update.h>
#include <common/logging.h>
#include "exchange/market-data/snapshot-synthesizer.h"
#include "exchange/market-data/shm-market-data-socket.h"

namespace Exchange {
    class MarketDataPublisher {
        public:
        // The incremental stream is in shared memory, only the snapshots need an address.
        // MarketDataPublisher(MEMarketUpdateLFQueue *market_updates, const std::string &iface, const std::string &snapshot_ip, int snapshot_port, const std::string &incremental_ip, int incremental_port);
        MarketDataPublisher(MEMarketUpdateLFQueue *market_updates, const std::string &iface, const std::string &snapshot_ip, int snapshot_port);
        // core ids -1 leave the threads unpinned.
        auto start(int core_id = -1, int snapshot_core_id = -1) noexcept -> void {
            run_ = true;
            thread_ = Common::createAndStartThread(core_id, "Exchange/MarketDataPublisher", [this]() { run(); });
            ASSERT(thread_ != nullptr, "Failed to start MarketData thread.");
            snapshot_synthesizer_->start(snapshot_core_id);
        }
        // Stops the publisher only, the synthesizer stops when it is deleted.
        auto stop() noexcept -> void {
            run_ = false;
        }
        ~MarketDataPublisher() {
            stop();
            // The publisher can be waiting for space in the snapshot queue: the synthesizer
            // keeps reading it until the publisher is done, then stops.
            if (thread_) { thread_->join(); delete thread_; thread_ = nullptr; }
            delete snapshot_synthesizer_;
            snapshot_synthesizer_ = nullptr;
        }
        private:
        // Every update: the engine's queue, the sequence number, where the update goes.
        MEMarketUpdateLFQueue *outgoing_md_updates_{nullptr};
        size_t next_inc_seq_num_ = 1;
        SnapshotSynthesizer *snapshot_synthesizer_ = nullptr;
        std::atomic<bool> run_{false};
        // Before incremental_socket_, which keeps a reference to it.
        Logger logger_;
        // Shared memory in place of the multicast socket (the multicast version is on main). The
        // snapshots stay on multicast.
        // Common::McastSocket incremental_socket_;
        ShmMarketDataSocket incremental_socket_;
        MDPMarketUpdateLFQueue snapshot_md_updates_;
        // Only at start and stop.
        std::thread* thread_ = nullptr;
        std::string time_str_;
        auto run() noexcept -> void;
    };
}
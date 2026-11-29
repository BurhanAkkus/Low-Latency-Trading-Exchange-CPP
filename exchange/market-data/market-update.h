#pragma once
#include "common/constants.h"
#include "common/types.h"
#include "common/lf-queue.h"
#include "common/perf-utils.h"
#include <sstream>
using namespace Common;

namespace Exchange{
#pragma pack(push,1)

    enum class MarketUpdateType:uint8_t{
        INVALID = 0,
        ADD = 1,
        MODIFY = 2,
        CANCEL = 3,
        TRADE = 4,
        CLEAR = 5,
        SNAPSHOT_START = 6,
        SNAPSHOT_END = 7
    };
    inline std::string marketUpdateTypeToString(MarketUpdateType marketUpdateType) noexcept{
        switch(marketUpdateType){
            case MarketUpdateType::INVALID:
                return "INVALID";
            case MarketUpdateType::ADD:
                return "ADD";
            case MarketUpdateType::MODIFY:
                return "MODIFY";
            case MarketUpdateType::CANCEL:
                return "CANCEL";
            case MarketUpdateType::TRADE:
                return "TRADE";
            case MarketUpdateType::CLEAR:
                return "CLEAR";
            case MarketUpdateType::SNAPSHOT_START:
                return "SNAPSHOT_START";
            case MarketUpdateType::SNAPSHOT_END:
                return "SNAPSHOT_END";
        }
        return "UNKNOWN";
    }

    struct MEMarketUpdate{
        // 8-byte fields first, in MEOrder's order, so each sits on an 8-byte offset of the struct.
        // The 1-byte ones last.
        Price price_{Price_INVALID};
        Qty qty_{Qty_INVALID};
        OrderId order_id_{OrderId_INVALID};
        TickerId ticker_id_{TickerId_INVALID};
        Side side_{Side::INVALID};
        MarketUpdateType type_{MarketUpdateType::INVALID};
        auto toString() const {
            std::stringstream ss;
            ss << "MEMarketUpdate"
                << " ["
                << " type:" << marketUpdateTypeToString(type_)
                << " ticker:" << tickerIdToString(ticker_id_)
                << " oid:" << orderIdToString(order_id_)
                << " side:" << sideToString(side_)
                << " qty:" << qtyToString(qty_)
                << " price:" << priceToString(price_)
                 << "]";
            return ss.str();
        }
    };

    struct MDPMarketUpdate {
        size_t seq_num_ = 0;
        MEMarketUpdate me_market_update_;
        auto toString() const {
        std::stringstream ss;
        ss << "MDPMarketUpdate"
            << " ["
            << " seq:" << seq_num_
            << " " << me_market_update_.toString()
            << "]";
        return ss.str();
        }
    };
#pragma pack(pop)
using MEMarketUpdateLFQueue = LFQueue<MEMarketUpdate, ME_MAX_MARKET_UPDATES>;
using MDPMarketUpdateLFQueue = LFQueue<MDPMarketUpdate,ME_MAX_MARKET_UPDATES>;
    // An ADD or CANCEL update's key for TRACE (common/perf-utils.h).
    inline auto traceKey(const MEMarketUpdate &update) noexcept {
        return updateKey(update.ticker_id_, update.order_id_, update.type_ == MarketUpdateType::CANCEL);
    }
}
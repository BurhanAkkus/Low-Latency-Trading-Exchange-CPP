#pragma once
#include "common/constants.h"
#include "common/types.h"
#include <sstream>
#include <iostream>
#include "common/lf-queue.h"
#include "common/perf-utils.h"
using namespace Common;

namespace Exchange{
#pragma pack(push,1)
    enum class ClientResponseType:uint8_t{
        INVALID = 0,
        ACCEPTED = 1,
        CANCELED = 2,
        FILLED = 3,
        CANCEL_REJECTED = 4,
        REJECTED = 5
    };
    inline std::string clientResponseTypeToString(ClientResponseType clientResponseType) noexcept{
        switch(clientResponseType){
            case ClientResponseType::INVALID:
                return "INVALID";
            case ClientResponseType::ACCEPTED:
                return "ACCEPTED";
            case ClientResponseType::CANCELED:
                return "CANCELLED";
            case ClientResponseType::FILLED:
                return "FILLED";
            case ClientResponseType::CANCEL_REJECTED:
                return "CANCEL_REJECTED";
            case ClientResponseType::REJECTED:
                return "REJECTED";
        }
        return "UNKNOWN";
    }

    struct MEClientResponse{
        // 8-byte fields first, in MEOrder's order, so each sits on an 8-byte offset of the struct.
        // The 1-byte ones last.
        Price price_{Price_INVALID};
        Qty exec_qty_{Qty_INVALID};
        Qty left_qty_{Qty_INVALID};
        ClientId client_id_{ClientId_INVALID};
        OrderId client_order_id_{OrderId_INVALID};
        OrderId market_order_id_{OrderId_INVALID};
        TickerId ticker_id_{TickerId_INVALID};
        Side side_{Side::INVALID};
        ClientResponseType type_{ClientResponseType::INVALID};

        inline std::string toString() const noexcept{
            std::stringstream ss;
            ss << "MEClientResponse";
            ss << "[";
            ss <<"type: " << clientResponseTypeToString(type_);
            ss <<" clientId: " << clientIdToString(client_id_);
            ss <<" tickerId: " << tickerIdToString(ticker_id_);
            ss <<" clientOrderId: " << orderIdToString(client_order_id_);
            ss <<" marketOrderId: " << orderIdToString(market_order_id_);
            ss <<" side: " << sideToString(side_);
            ss <<" price: " << priceToString(price_);
            ss <<" executedQuantity: " << qtyToString(exec_qty_);
            ss <<" leftQuantity: " << qtyToString(left_qty_);
            ss << "]";
            return ss.str();
        }
    };
    struct OMClientResponse {
        size_t seq_num_ = 0;
        MEClientResponse me_client_response_;
        auto toString() const {
        std::stringstream ss;
        ss << "OMClientResponse"
            << " ["
            << "seq:" << seq_num_
            << " " << me_client_response_.toString()
            << "]";
        return ss.str();
        }
    };
#pragma pack(pop)
using ClientResponseLFQueue = LFQueue<MEClientResponse, ME_MAX_CLIENT_UPDATES>;
    // The key for TRACE (common/perf-utils.h) of the request a final response answers: ACCEPTED and
    // REJECTED answer a NEW, CANCELED and CANCEL_REJECTED a CANCEL.
    inline auto traceKey(const MEClientResponse &response) noexcept {
        return requestKey(response.client_id_, response.client_order_id_,
                          response.type_ == ClientResponseType::CANCELED || response.type_ == ClientResponseType::CANCEL_REJECTED);
    }
}
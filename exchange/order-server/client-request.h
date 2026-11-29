#pragma once
#include "common/types.h"
#include "common/macros.h"
#include "common/constants.h"
#include "common/lf-queue.h"
#include "common/perf-utils.h"
#include <sstream>
using namespace Common;

namespace Exchange{
#pragma pack(push,1) // No padding in types we'll push to wire.
    enum class ClientRequestType:uint8_t{
        INVALID = 0,
        NEW = 1,
        CANCEL = 2
        // No Modify, Modify will be simulated by cancel + new.
    };

    inline std::string clientREquestTypeToString(ClientRequestType clientRequestType) noexcept{
        switch(clientRequestType){
            case ClientRequestType::INVALID:
                return "INVALID";
            case ClientRequestType::NEW:
                return "NEW";
            case ClientRequestType::CANCEL:
                return "CANCEL";
        }
        return "UNKNOWN";
    }

    struct MEClientRequest{
        // 8-byte fields first, in MEOrder's order, so each sits on an 8-byte offset of the struct.
        // The 1-byte ones last.
        Price price_ = Price_INVALID;
        Qty qty_ = Qty_INVALID;
        ClientId client_id_ = ClientId_INVALID;
        OrderId order_id_ = OrderId_INVALID;
        TickerId ticker_id_ = TickerId_INVALID;
        Side side_ = Side::INVALID;
        ClientRequestType type_ = ClientRequestType::INVALID;
        auto toString() const noexcept{
            std::stringstream ss;
            ss << "MEClientRequest";
            ss << "[";
            ss << "type: " << clientREquestTypeToString(type_);
            ss << " orderId: " << orderIdToString(order_id_);
            ss << " tickerId: " << tickerIdToString(ticker_id_);
            ss << " clientId: " << clientIdToString(client_id_);
            ss << " price: " << priceToString(price_);
            ss << " quantity: " << qtyToString(qty_);
            ss << " side: " << sideToString(side_);
            ss << "]";
            return ss.str();
        }
    };
    struct OMClientRequest {
        size_t seq_num_ = 0;
        // The client's TSC just before it writes the request: the order server sorts by it.
        uint64_t send_tsc_ = 0;
        MEClientRequest me_client_request_;
        auto toString() const {
        std::stringstream ss;
        ss << "OMClientRequest"
            << " ["
            << "seq:" << seq_num_
            << " send_tsc:" << send_tsc_
            << " " << me_client_request_.toString()
            << "]";
        return ss.str();
        }
    };
#pragma pack(pop)
using ClientRequestLFQueue = LFQueue<MEClientRequest, ME_MAX_CLIENT_UPDATES>;
    // The request's key for TRACE (common/perf-utils.h).
    inline auto traceKey(const MEClientRequest &request) noexcept {
        return requestKey(request.client_id_, request.order_id_, request.type_ == ClientRequestType::CANCEL);
    }
}
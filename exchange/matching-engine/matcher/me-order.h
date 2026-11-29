#pragma once
#include "common/types.h"
#include "common/constants.h"
#include <sstream>
using namespace Common;

namespace Exchange{
// ToDo 
// align objects to 64 bytes.
    struct MEOrder {
    // Its price level's list.
    MEOrder* next_order_ = nullptr;
    MEOrder* prev_order_ = nullptr;
    // What matching reads.
    Price price_ = Price_INVALID;
    Qty qty_ = Qty_INVALID;
    // Whose order it is, for the responses and market updates.
    ClientId client_id_ = ClientId_INVALID;
    OrderId client_order_id_ = OrderId_INVALID;
    OrderId market_order_id_ = OrderId_INVALID;
    TickerId ticker_id_ = TickerId_INVALID;
    // Small ones last: no holes.
    // Where this order is in its book's resting orders, set when it starts resting.
    uint16_t resting_place_ = 0;
    Side side_ = Side::INVALID;
    MEOrder() = default;
    MEOrder(TickerId ticker_id, ClientId client_id, OrderId
      client_order_id, OrderId market_order_id, Side side,
      Price price,Qty qty,MEOrder *next_order, MEOrder *prev_order) noexcept
        :     next_order_{next_order},
              prev_order_{prev_order},
              price_(price),
              qty_(qty),
              client_id_(client_id),
              client_order_id_(client_order_id),
              market_order_id_(market_order_id),
              ticker_id_(ticker_id),
              side_(side) {}
    auto toString() const -> std::string;
  };
  struct MEOrdersAtPrice{
    MEOrder* first_order_ = nullptr;
  };
}
#include "order-book.h"
#include "exchange/matching-engine/matcher/matching-engine.h"
using namespace Common;

namespace Exchange{
    MEOrderBook::MEOrderBook(MatchingEngine *matching_engine, TickerId ticker_id, Logger *logger)
        : matching_engine_{matching_engine},
        ticker_id_(ticker_id),
        logger_(logger) {
            ask_sentinel_order_.price_ = ME_MAX_PRICE_LEVELS + 1;
            ask_sentinel_order_.next_order_ = ask_sentinel_order_.prev_order_ = &ask_sentinel_order_;
            sell_orders[ME_MAX_PRICE_LEVELS + 1].first_order_ = &ask_sentinel_order_;
            setLevel(ask_levels_, ME_MAX_PRICE_LEVELS + 1);
            bid_sentinel_order_.price_ = 0;
            bid_sentinel_order_.next_order_ = bid_sentinel_order_.prev_order_ = &bid_sentinel_order_;
            buy_orders[0].first_order_ = &bid_sentinel_order_;
            setLevel(bid_levels_, 0);
        };
    MEOrderBook::~MEOrderBook(){
        logger_->log("Destroying OrderBook for ticker % at %",ticker_id_ , getCurrentTimeStr(&time_str_));
        matching_engine_ = nullptr;
    }
    void MEOrderBook::add(ClientId client_id, OrderId client_order_id, Side side, Price price, Qty qty) noexcept{
        // send accepted ClientResponse
        if(resting_orders_.find(client_id, client_order_id) != nullptr){
            client_response_ = {.price_ = price, .exec_qty_ = 0, .left_qty_ = 0,
                .client_id_ = client_id, .client_order_id_ = client_order_id,
                .market_order_id_ = OrderId_INVALID, .ticker_id_ = ticker_id_,
                .side_ = side, .type_ = ClientResponseType::REJECTED};
            matching_engine_->sendClientResponse(&client_response_);
            return;
        }
        const auto new_market_order_id = getNextOrderId();
        client_response_ = {.price_ = price, .exec_qty_ = 0, .left_qty_ = qty,
            .client_id_ = client_id, .client_order_id_ = client_order_id,
            .market_order_id_ = new_market_order_id, .ticker_id_ = ticker_id_,
            .side_ = side, .type_ = ClientResponseType::ACCEPTED};
        matching_engine_->sendClientResponse(&client_response_);
        if(side == Side::SELL){
            addSellOrder(client_id,client_order_id,price,qty, new_market_order_id);
        }else{
            addBuyOrder(client_id,client_order_id,price,qty,new_market_order_id);
        }
    }
    
    void MEOrderBook::addSellOrder(ClientId client_id, OrderId client_order_id,  Price price, Qty qty, OrderId new_market_order_id) noexcept{
        // START_MEASURE(Exchange_MEOrderBook_checkForMatch);
        const auto leaves_qty = remainingFromMatchingSell(price, qty, client_id, client_order_id, new_market_order_id);
        // END_MEASURE(Exchange_MEOrderBook_checkForMatch, (*logger_));
        if(LIKELY(leaves_qty)){
            // START_MEASURE(Exchange_MEOrderBook_addOrder);
            // Add to price list
            MEOrdersAtPrice& level = sell_orders[price];
            MEOrder* level_head = level.first_order_;
            MEOrder* order;
            if(LIKELY(level_head)){
                order = order_memory_pool_.allocate(ticker_id_, client_id,
                    client_order_id, new_market_order_id, Side::SELL, price,
                    leaves_qty, level_head, level_head->prev_order_);
                level_head->prev_order_->next_order_ = order;
                level_head->prev_order_ = order;
            }
            else{
                order = order_memory_pool_.allocate(ticker_id_, client_id,
                    client_order_id, new_market_order_id, Side::SELL, price,
                    leaves_qty, nullptr, nullptr);
                order->next_order_ = order->prev_order_ = order;
                level.first_order_ = order;
                setLevel(ask_levels_, price);
            }
            // update heads
            compareAndAssignMin(head_of_ask_,price);
            // update client Orders;
            resting_orders_.insert(order);
            // END_MEASURE(Exchange_MEOrderBook_addOrder, (*logger_));
            // send market update.
            market_update_ = {.price_ = price, .qty_ = leaves_qty, .order_id_ = new_market_order_id,
                .ticker_id_ = ticker_id_, .side_ = Side::SELL, .type_ = MarketUpdateType::ADD};
            matching_engine_->sendMarketUpdate(&market_update_);
        }
    }   
    void MEOrderBook::addBuyOrder(ClientId client_id, OrderId client_order_id, Price price, Qty qty, OrderId new_market_order_id) noexcept{
        // START_MEASURE(Exchange_MEOrderBook_checkForMatch);
        const auto leaves_qty = remainingFromMatchingBuy(price, qty, client_id, client_order_id, new_market_order_id);
        // END_MEASURE(Exchange_MEOrderBook_checkForMatch, (*logger_));
        if(LIKELY(leaves_qty)){
            // START_MEASURE(Exchange_MEOrderBook_addOrder);
            // Add to price list
            MEOrdersAtPrice& level = buy_orders[price];
            MEOrder* level_head = level.first_order_;
            MEOrder* order;
            if(LIKELY(level_head)){
                order = order_memory_pool_.allocate(ticker_id_, client_id,
                    client_order_id, new_market_order_id, Side::BUY, price,
                    leaves_qty, level_head, level_head->prev_order_);
                level_head->prev_order_->next_order_ = order;
                level_head->prev_order_ = order;
            }
            else{
                order = order_memory_pool_.allocate(ticker_id_, client_id,
                    client_order_id, new_market_order_id, Side::BUY, price,
                    leaves_qty, nullptr, nullptr);
                order->next_order_ = order->prev_order_ = order;
                level.first_order_ = order;
                setLevel(bid_levels_, price);
            }
            //update head
            if (price > head_of_bid_) head_of_bid_ = price;
            // update client Orders;
            resting_orders_.insert(order);
            // END_MEASURE(Exchange_MEOrderBook_addOrder, (*logger_));
            // send market update.
            market_update_ = {.price_ = price, .qty_ = leaves_qty, .order_id_ = new_market_order_id,
                .ticker_id_ = ticker_id_, .side_ = Side::BUY, .type_ = MarketUpdateType::ADD};
            matching_engine_->sendMarketUpdate(&market_update_);
        }
    }

    // ToDo - Optimize
    // erase all orders at once from a level.
    Qty MEOrderBook::remainingFromMatchingBuy(Price price, Qty qty,ClientId client_id, OrderId client_order_id, OrderId new_market_order_id) noexcept{
        auto best_offer = getBestSellOrder();
        auto tail = best_offer->prev_order_;
        while(best_offer->price_ <= price && qty){
            // START_MEASURE(Exchange_MEOrderBook_match);
            auto fill = std::min(qty,best_offer->qty_);
            qty -= fill;
            best_offer->qty_ -= fill;
            // send client responses.
            // aggressor
            client_response_ = {.price_ = best_offer->price_, .exec_qty_ = fill, .left_qty_ = qty,
                .client_id_ = client_id, .client_order_id_ = client_order_id,
                .market_order_id_ = new_market_order_id, .ticker_id_ = ticker_id_,
                .side_ = Side::BUY, .type_ = ClientResponseType::FILLED};
            matching_engine_->sendClientResponse(&client_response_);
            // passive
            client_response_ = {.price_ = best_offer->price_, .exec_qty_ = fill, .left_qty_ = best_offer->qty_,
                .client_id_ = best_offer->client_id_, .client_order_id_ = best_offer->client_order_id_,
                .market_order_id_ = best_offer->market_order_id_, .ticker_id_ = ticker_id_,
                .side_ = Side::SELL, .type_ = ClientResponseType::FILLED};
            matching_engine_->sendClientResponse(&client_response_);
            // Trade Happened
            market_update_ = {.price_ = best_offer->price_, .qty_ = fill, .order_id_ = OrderId_INVALID,
                .ticker_id_ = best_offer->ticker_id_, .side_ = Side::BUY, .type_ = MarketUpdateType::TRADE};
            matching_engine_->sendMarketUpdate(&market_update_);

            // Passive order completely filled.
            if(best_offer->qty_ == 0){
                market_update_ = {.price_ = best_offer->price_, .qty_ = 0, .order_id_ = best_offer->market_order_id_,
                    .ticker_id_ = ticker_id_, .side_ = Side::SELL, .type_ = MarketUpdateType::CANCEL};
                matching_engine_->sendMarketUpdate(&market_update_);
                // START_MEASURE(Exchange_MEOrderBook_removeOrder);
                resting_orders_.erase(best_offer);
                // Level completely consumed.
                if(UNLIKELY(best_offer == tail)){
                    sell_orders[best_offer->price_].first_order_ = nullptr;
                    clearLevel(ask_levels_, best_offer->price_);
                    order_memory_pool_.deallocate(best_offer);
                    findNextSellHead();
                    best_offer = getBestSellOrder();
                    tail = best_offer->prev_order_;
                }
                // There are still left in the level.
                else{
                    best_offer = best_offer->next_order_;
                    order_memory_pool_.deallocate(best_offer->prev_order_);
                }
                // END_MEASURE(Exchange_MEOrderBook_removeOrder, (*logger_));
            }
            else{
                market_update_ = {.price_ = best_offer->price_, .qty_ = best_offer->qty_, .order_id_ = best_offer->market_order_id_,
                    .ticker_id_ = ticker_id_, .side_ = Side::SELL, .type_ = MarketUpdateType::MODIFY};
                matching_engine_->sendMarketUpdate(&market_update_);
            }
            // END_MEASURE(Exchange_MEOrderBook_match, (*logger_));
        }
        // A sentinel order relinks to itself.
        sell_orders[best_offer->price_].first_order_ = best_offer;
        best_offer->prev_order_ = tail;
        tail->next_order_ = best_offer;
        return qty;
    }
    
    Qty MEOrderBook::remainingFromMatchingSell(Price price, Qty qty,ClientId client_id, OrderId client_order_id, OrderId new_market_order_id) noexcept{   
        auto best_offer = getBestBuyOrder();
        auto tail = best_offer->prev_order_;
        while(best_offer->price_ >= price && qty){
            // START_MEASURE(Exchange_MEOrderBook_match);
            auto fill = std::min(qty,best_offer->qty_);
            qty -= fill;
            best_offer->qty_ -= fill;
            // send client responses.
            // aggressor
            client_response_ = {.price_ = best_offer->price_, .exec_qty_ = fill, .left_qty_ = qty,
                .client_id_ = client_id, .client_order_id_ = client_order_id,
                .market_order_id_ = new_market_order_id, .ticker_id_ = ticker_id_,
                .side_ = Side::SELL, .type_ = ClientResponseType::FILLED};
            matching_engine_->sendClientResponse(&client_response_);
            // passive
            client_response_ = {.price_ = best_offer->price_, .exec_qty_ = fill, .left_qty_ = best_offer->qty_,
                .client_id_ = best_offer->client_id_, .client_order_id_ = best_offer->client_order_id_,
                .market_order_id_ = best_offer->market_order_id_, .ticker_id_ = ticker_id_,
                .side_ = Side::BUY, .type_ = ClientResponseType::FILLED};
            matching_engine_->sendClientResponse(&client_response_);
            // Trade Happened
            market_update_ = {.price_ = best_offer->price_, .qty_ = fill, .order_id_ = OrderId_INVALID,
                .ticker_id_ = best_offer->ticker_id_, .side_ = Side::SELL, .type_ = MarketUpdateType::TRADE};
            matching_engine_->sendMarketUpdate(&market_update_);

            // Passive order completely filled.
            if(best_offer->qty_ == 0){
                market_update_ = {.price_ = best_offer->price_, .qty_ = 0, .order_id_ = best_offer->market_order_id_,
                    .ticker_id_ = ticker_id_, .side_ = Side::BUY, .type_ = MarketUpdateType::CANCEL};
                matching_engine_->sendMarketUpdate(&market_update_);
                // START_MEASURE(Exchange_MEOrderBook_removeOrder);
                resting_orders_.erase(best_offer);
                // Level completely consumed.
                if(UNLIKELY(best_offer == tail)){
                    buy_orders[best_offer->price_].first_order_ = nullptr;
                    clearLevel(bid_levels_, best_offer->price_);
                    order_memory_pool_.deallocate(best_offer);
                    findNextBuyHead();
                    best_offer = getBestBuyOrder();
                    tail = best_offer->prev_order_;
                }
                // There are still left in the level.
                else{
                    best_offer = best_offer->next_order_;
                    order_memory_pool_.deallocate(best_offer->prev_order_);
                }
                // END_MEASURE(Exchange_MEOrderBook_removeOrder, (*logger_));
            }
            else{
                market_update_ = {.price_ = best_offer->price_, .qty_ = best_offer->qty_, .order_id_ = best_offer->market_order_id_,
                    .ticker_id_ = ticker_id_, .side_ = Side::BUY, .type_ = MarketUpdateType::MODIFY};
                matching_engine_->sendMarketUpdate(&market_update_);
            }
            // END_MEASURE(Exchange_MEOrderBook_match, (*logger_));
        }
        // A sentinel order relinks to itself.
        buy_orders[best_offer->price_].first_order_ = best_offer;
        best_offer->prev_order_ = tail;
        tail->next_order_ = best_offer;
        return qty;
    }


    void MEOrderBook::cancel(ClientId client_id, OrderId client_order_id) noexcept{
        auto order = resting_orders_.find(client_id, client_order_id);
        if(UNLIKELY(order == nullptr)){
            client_response_ = {.price_ = Price_INVALID, .exec_qty_ = Qty_INVALID, .left_qty_ = Qty_INVALID,
                .client_id_ = client_id, .client_order_id_ = client_order_id,
                .market_order_id_ = OrderId_INVALID, .ticker_id_ = ticker_id_,
                .side_ = Side::INVALID, .type_ = ClientResponseType::CANCEL_REJECTED};
            matching_engine_->sendClientResponse(&client_response_);
            return;
        }
        client_response_ = {.price_ = order->price_, .exec_qty_ = 0, .left_qty_ = 0,
            .client_id_ = order->client_id_, .client_order_id_ = order->client_order_id_,
            .market_order_id_ = order->market_order_id_, .ticker_id_ = ticker_id_,
            .side_ = order->side_, .type_ = ClientResponseType::CANCELED};
        matching_engine_->sendClientResponse(&client_response_);
        market_update_ = {.price_ = order->price_, .qty_ = 0, .order_id_ = order->market_order_id_,
            .ticker_id_ = ticker_id_, .side_ = order->side_, .type_ = MarketUpdateType::CANCEL};
        matching_engine_->sendMarketUpdate(&market_update_);
        // START_MEASURE(Exchange_MEOrderBook_removeOrder);
        if(order->side_ == Side::BUY){ 
            eraseBuyOrder(order);
        }
        else{
            eraseSellOrder(order);
        }
        // END_MEASURE(Exchange_MEOrderBook_removeOrder, (*logger_));
    }
        
    // Removes a cancelled order from its level, keeps the level bits and the head up to date.
    void MEOrderBook::eraseSellOrder(MEOrder* order) noexcept {
        // remove from client orders.
        resting_orders_.erase(order);
        auto& level = sell_orders[order->price_];
        // only order left at price
        if(order->next_order_ == order){
            level.first_order_ = nullptr;
            clearLevel(ask_levels_, order->price_);
            if(UNLIKELY( head_of_ask_== order->price_)){findNextSellHead();}
        }
        else{
            order->next_order_->prev_order_ = order->prev_order_;
            order->prev_order_->next_order_ = order->next_order_;
            if(level.first_order_ == order){
                level.first_order_ = order->next_order_;
            }
        }
        // deallocate order.
        order_memory_pool_.deallocate(order);
    }
    void MEOrderBook::eraseBuyOrder(MEOrder* order) noexcept {
        // remove from client orders.
        resting_orders_.erase(order);
        auto& level = buy_orders[order->price_];
        // only order left at price
        if(order->next_order_ == order){
            level.first_order_ = nullptr;
            clearLevel(bid_levels_, order->price_);
            if(UNLIKELY(head_of_bid_ == order->price_)){findNextBuyHead();}
        }
        else{
            order->next_order_->prev_order_ = order->prev_order_;
            order->prev_order_->next_order_ = order->next_order_;
            if(level.first_order_ == order){
                level.first_order_ = order->next_order_;
            }
        }
        // deallocate order.
        order_memory_pool_.deallocate(order);
    }

    //ToDo
    // Linear scan vs bitmap scan
    // The old head level just emptied, every other ask is above it: the new head is the lowest
    // set bit from the head's word up. The sentinel ends the search, ME_MAX_PRICE_LEVELS + 1
    // if there are no asks left.
    inline void MEOrderBook::findNextSellHead() noexcept {
        size_t w = head_of_ask_ / 64;
        while(!ask_levels_[w]) w++;
        head_of_ask_ = w * 64 + std::countr_zero(ask_levels_[w]);
    }
    // Every other bid is below the old head: highest set bit from the head's word down, the
    // sentinel ends the search at 0 if there are no bids left.
    inline void MEOrderBook::findNextBuyHead() noexcept {
        size_t w = head_of_bid_ / 64;
        while(!bid_levels_[w]) w--;
        head_of_bid_ = w * 64 + 63 - std::countl_zero(bid_levels_[w]);
    }
}
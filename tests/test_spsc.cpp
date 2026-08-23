#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <vector>
#include <thread>
#include <carrot/spsc.hpp>

TEST_CASE("SPSC Queue - Basic Operations", "[spsc][unit]") {
    carrot::spsc_queue<int, 4> q;
    int val = 0;

    REQUIRE_FALSE(q.try_dequeue(val));

    REQUIRE(q.enqueue(10));
    REQUIRE(q.enqueue(20));

    REQUIRE(q.try_dequeue(val));
    REQUIRE(val == 10);

    REQUIRE(q.try_dequeue(val));
    REQUIRE(val == 20);

    REQUIRE_FALSE(q.try_dequeue(val));
}

TEST_CASE("SPSC Queue - Capacity and Wrap Around", "[spsc][unit]") {
    carrot::spsc_queue<int, 4> q;

    REQUIRE(q.enqueue(1));
    REQUIRE(q.enqueue(2));
    REQUIRE(q.enqueue(3));
    REQUIRE(q.enqueue(4));
    REQUIRE_FALSE(q.enqueue(5));

    int val = 0;

    REQUIRE((q.try_dequeue(val) && val == 1));
    REQUIRE(q.enqueue(5));
    REQUIRE_FALSE(q.enqueue(6));

    REQUIRE((q.try_dequeue(val) && val == 2));
    REQUIRE((q.try_dequeue(val) && val == 3));
    REQUIRE((q.try_dequeue(val) && val == 4));
    REQUIRE((q.try_dequeue(val) && val == 5));
    REQUIRE_FALSE(q.try_dequeue(val));

    REQUIRE(q.dropped_count() == 2);
}

TEST_CASE("SPSC Queue - Try Discard", "[spsc][unit]") {
    carrot::spsc_queue<int, 4> q;
    REQUIRE(q.enqueue(100));
    REQUIRE(q.try_discard());

    int val = 0;
    REQUIRE_FALSE(q.try_dequeue(val));
}

TEST_CASE("SPSC Queue - Bulk Operations", "[spsc][unit]") {
    auto [tx, rx] = carrot::make_channel<int, 16, carrot::drop_policy, carrot::poll_policy>();

    std::vector<int> input = {10, 20, 30, 40, 50};
    std::size_t sent = tx.send_bulk(input.begin(), input.end());
    REQUIRE(sent == 5);

    std::vector<int> output;
    output.reserve(10);
    std::size_t received = rx.recv_bulk(output, 10);

    REQUIRE(received == 5);
    REQUIRE(output == input);
}

TEST_CASE("SPSC Queue - Wait Policy", "[spsc][unit]") {
    auto [tx, rx] = carrot::make_channel<int, 8, carrot::drop_policy, carrot::wait_policy>();

    std::thread consumer([rx = std::move(rx)]() mutable {
        int val = 0;
        REQUIRE(rx.recv(val));
        REQUIRE(val == 999);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    REQUIRE(tx.send(999));

    consumer.join();
}

TEST_CASE("SPSC Queue - Concurrency Integrity", "[spsc][unit]") {
    constexpr int num_items = 100000;
    auto [tx, rx] = carrot::make_channel<int, 1024, carrot::drop_policy, carrot::wait_policy>();

    std::thread producer([tx = std::move(tx)]() mutable {
        for (int i = 0; i < num_items; ++i) {
            while (!tx.send(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([rx = std::move(rx)]() mutable {
        int expected = 0;
        while (expected < num_items) {
            int val = 0;
            if (rx.recv(val)) {
                REQUIRE(val == expected);
                ++expected;
            }
        }
    });

    producer.join();
    consumer.join();
}
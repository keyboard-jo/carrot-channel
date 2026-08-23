#include <catch2/catch_test_macros.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <carrot/spsc.hpp>

TEST_CASE("SPSC Queue - Single-Threaded Micro-Benchmarks", "[benchmark][spsc][single_thread]") {
    constexpr std::size_t Capacity = 1024;

    carrot::spsc_queue<int, Capacity, carrot::drop_policy> queue;
    int out_val = 0;

    BENCHMARK("Enqueue & Dequeue Roundtrip") {
        bool enqueued = queue.enqueue(42);
        bool dequeued = queue.try_dequeue(out_val);

        return enqueued && dequeued && (out_val == 42);
    };
}


TEST_CASE("SPSC Queue - Bulk Operations Benchmarks", "[benchmark][spsc][bulk]") {
    constexpr std::size_t Capacity = 4096;
    constexpr std::size_t BatchSize = 64;

    carrot::spsc_queue<int, Capacity, carrot::drop_policy> queue;
    std::vector<int> input_data(BatchSize, 1337);
    std::vector<int> output_data;
    output_data.reserve(BatchSize);

    BENCHMARK("Bulk Enqueue + Dequeue (64 elements)") {
        std::size_t written = queue.enqueue_bulk(input_data.begin(), input_data.end());
        
        output_data.clear();
        std::size_t read = queue.dequeue_bulk(output_data, BatchSize);
        return written + read;
    };
}


TEST_CASE("SPSC Channel - Persistent Worker Thread Benchmarks", "[benchmark][spsc][persistent]") {
    constexpr std::size_t Capacity = 8192;
    constexpr std::size_t MessageCount = 100'000;
    constexpr std::size_t BatchSize = 64;

    // ------------------------------------------------------------------------
    // Test 1: Single-Item Concurrent Throughput
    // ------------------------------------------------------------------------
    {
        auto [tx, rx] = carrot::make_channel<
            int, 
            Capacity, 
            carrot::spin_policy, 
            carrot::wait_policy
        >();

        std::atomic<bool> running{true};
        std::atomic<bool> start_signal{false};

        std::thread consumer([&, rx = std::move(rx)]() mutable {
            while (running.load(std::memory_order_relaxed)) {
                while (!start_signal.load(std::memory_order_acquire) && running.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                if (!running.load(std::memory_order_relaxed)) break;

                int val = 0;
                for (std::size_t i = 0; i < MessageCount; ++i) {
                    rx.recv(val);
                }
                start_signal.store(false, std::memory_order_release);
            }
        });

        BENCHMARK_ADVANCED("Persistent Concurrent Single-Item (100k)")
        (Catch::Benchmark::Chronometer meter) {
            meter.measure([&] {
                start_signal.store(true, std::memory_order_release);

                for (std::size_t i = 0; i < MessageCount; ++i) {
                    tx.send(static_cast<int>(i));
                }

                while (start_signal.load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
                return MessageCount;
            });
        };

        running.store(false, std::memory_order_release);
        start_signal.store(true, std::memory_order_release);
        if (consumer.joinable()) consumer.join();
    }


    // ------------------------------------------------------------------------
    // Test 2: Bulk Concurrent Throughput (Batches of 64)
    // ------------------------------------------------------------------------
    {
        auto [tx, rx] = carrot::make_channel<
            int, 
            Capacity, 
            carrot::spin_policy, 
            carrot::wait_policy
        >();

        std::atomic<bool> running{true};
        std::atomic<bool> start_signal{false};
        constexpr std::size_t TotalBatches = MessageCount / BatchSize;

        std::thread consumer([&, rx = std::move(rx)]() mutable {
            std::vector<int> batch;
            batch.reserve(BatchSize);

            while (running.load(std::memory_order_relaxed)) {
                while (!start_signal.load(std::memory_order_acquire) && running.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                if (!running.load(std::memory_order_relaxed)) break;

                for (std::size_t i = 0; i < TotalBatches; ++i) {
                    batch.clear();
                    rx.recv_bulk(batch, BatchSize);
                }
                start_signal.store(false, std::memory_order_release);
            }
        });

        // Pre-allocated OUTSIDE the benchmark timer to isolate vector setup costs
        std::vector<int> send_batch(BatchSize, 42);

        BENCHMARK_ADVANCED("Persistent Concurrent Bulk (100k in Batches of 64)")
        (Catch::Benchmark::Chronometer meter) {
            meter.measure([&] {
                start_signal.store(true, std::memory_order_release);

                for (std::size_t i = 0; i < TotalBatches; ++i) {
                    tx.send_bulk(send_batch.begin(), send_batch.end());
                }

                while (start_signal.load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
                return TotalBatches;
            });
        };

        running.store(false, std::memory_order_release);
        start_signal.store(true, std::memory_order_release);
        if (consumer.joinable()) consumer.join();
    }
}
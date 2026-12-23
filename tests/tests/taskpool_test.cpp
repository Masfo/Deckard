#include <catch2/catch_test_macros.hpp>

import std;
import deckard.taskpool;

TEST_CASE("taskpool tasks can submit tasks", "[taskpool]")
{
	std::atomic<int> count{};
	deckard::taskpool::taskpool pool{1};

	pool.submit([&count](deckard::taskpool::taskpool& pool)
	{
		++count;
		pool.submit([&count]([[maybe_unused]] deckard::taskpool::taskpool&) noexcept
		{
			++count;
		});
	});

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{1};
	while (count.load() != 2 and std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(count == 2);
}
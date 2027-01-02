export module deckard.taskpool;

import std;
import deckard.types;
import deckard.threadutil;
import deckard.debug;

namespace deckard::taskpool
{

	// Taskpool job counter for simple coordination
	//
	// auto job_id = pool.createjob("frequency_map", 50); // this task has 50 parts
	// Divide buffers into threads, each thread
	//
	// each run decrements task, then another task just checks if "frequency_map" job == 0, and merges results
	// if we dont know how many tasks there going to be in a job but we know the end task
	// we can just set "job" = 1 when done, and some merge task can just check if "job" == 1
	//
	// std::unordered_map<std::string, std::atomic_int> job_counters;

	/*


			auto add_hash = [](std::string hashstring)
			{
				std::unique_lock<std::mutex> lock(job_mutex);
				hashlist.push_back(hashstring);
			};


			pool.push("hash", []([[maybe_unused]] threadpool &pool)
			{
				auto hash = sha256::hash("file.txt");
			   add_hash(hash.str());			// each job can add to the list
			});




	*/

	export class taskpool
	{
	public:
		explicit taskpool(u64 count = std::thread::hardware_concurrency())
		{
			count = std::max<u64>(1, count);
			dbg::println("taskpool: creating {} threads", count);

			workers.reserve(count);
			for (u64 i = 0; i < count; ++i)
			{
				workers.emplace_back(
				  [this, i](std::stop_token st)
				  {
					  const auto name = std::format("taskpool worker {}", i);
					  thread::set_thread_name(name);

					  while (true)
					  {
						  std::move_only_function<void(taskpool&)> task;
						  {
							  std::unique_lock lock{mutex};
							  if (not cv.wait(lock, st, [this] { return not tasks.empty(); }))
								  return;
							  task = std::move(tasks.front());
							  tasks.pop_front();
							  ++active;
						  }
						  task(*this);
						  task = {};
						  {
							  std::scoped_lock lock{mutex};
							  --active;
							  if (tasks.empty() and active == 0)
								  done_cv.notify_all();
						  }
					  }
				  });
			}
		}

		template<class F>
		requires std::invocable<std::decay_t<F>&, taskpool&> or std::invocable<std::decay_t<F>&>
		void submit(F&& f)
		{
			{
				std::scoped_lock lock{mutex};
				if constexpr (std::invocable<std::decay_t<F>&, taskpool&>)
					tasks.emplace_back(std::forward<F>(f));
				else
					tasks.emplace_back([f = std::forward<F>(f)](taskpool&) mutable { std::invoke(f); });
			}
			cv.notify_one();
		}

		void wait_for_all()
		{
			std::unique_lock lock{mutex};
			done_cv.wait(lock, [this] { return tasks.empty() and active == 0; });
		}

	private:
		std::mutex                                           mutex;
		std::condition_variable_any                          cv;
		std::condition_variable                              done_cv;
		u64                                                  active{};
		std::deque<std::move_only_function<void(taskpool&)>> tasks;
		std::vector<std::jthread>                            workers;
	};


} // namespace deckard::taskpool

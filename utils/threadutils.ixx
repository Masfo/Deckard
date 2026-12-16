module;

export module deckard.threadutil;

import std;
import deckard.types;
import deckard.function_ref;
import deckard.debug;
#ifdef _WIN32
import deckard.platform;
#endif

namespace deckard::thread
{
	export template<typename T>
	class threadsafe
	{
	private:
		T          value;
		std::mutex mutex;

	public:
		template<typename... Args>
		threadsafe(Args&&... args)
			: value(std::forward<Args>(args)...)
		{
		}

		template<typename F>
		auto with_lock(F&& f) -> decltype(f(value))
		{
			std::lock_guard lock(mutex);
			return f(value);
		}
	};

	export void set_thread_name([[maybe_unused]] std::string_view threadname) 
	{
		//
		platform::set_thread_name(threadname); 
	}


} // namespace deckard::thread

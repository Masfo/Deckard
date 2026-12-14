export module deckard.circular_buffer;

import std;
import deckard.types;
import deckard.assert;

namespace deckard
{
	export template<typename T>
	class circular_buffer
	{
	private:
		std::vector<T> buffer;
		u32            head{0};
		u32            count{0};


	public:
		explicit circular_buffer(u64 capacity)
			: buffer(capacity)
		{
		}

		void push(const T& item)
		{
			buffer[head] = item;
			head         = (head + 1) % buffer.size();
			if (count < buffer.size())
				++count;
		}



		const T& operator[](u64 index) const { return buffer[(head + index) % buffer.size()]; }

		[[nodiscard]] u32 size() const noexcept { return count; }
		[[nodiscard]] usize capacity() const noexcept { return buffer.size(); }

		void clear() noexcept { head = 0; count = 0; }
	};

} // namespace deckard

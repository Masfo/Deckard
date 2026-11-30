export module deckard.utf8:decode;
import deckard.log;

import :codepoints;

import std;
import deckard.types;
import deckard.as;
import deckard.assert;
import deckard.helpers;

export namespace deckard::utf8
{

	/*
	Copyright (c) 2008-2009 Bjoern Hoehrmann <bjoern@hoehrmann.de>
	https://bjoern.hoehrmann.de/utf-8/decoder/dfa/

	Permission is hereby granted, free of charge, to any person obtaining a copy of this
	software and associated documentation files (the "Software"), to deal in the Software
	without restriction, including without limitation the rights to use, copy, modify,
	merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
	permit persons to whom the Software is furnished to do so, subject to the following conditions:

	The above copyright notice and this permission notice shall be included in all copies or
	substantial portions of the Software.

	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
	BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
	NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
	DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
	*/

	constexpr std::array<u8, 364> utf8_table{
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
	  1,  1,  1,  1,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  9,  7,  7,  7,  7,  7,  7,  7,  7,
	  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  8,  8,  2,  2,
	  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
	  10, 3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  4,  3,  3,  11, 6,  6,  6,  5,  8,  8,  8,  8,  8,  8,  8,
	  8,  8,  8,  8,  0,  12, 24, 36, 60, 96, 84, 12, 12, 12, 48, 72, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
	  12, 0,  12, 12, 12, 12, 12, 0,  12, 0,  12, 12, 12, 24, 12, 12, 12, 12, 12, 24, 12, 24, 12, 12, 12, 12, 12, 12,
	  12, 12, 12, 24, 12, 12, 12, 12, 12, 24, 12, 12, 12, 12, 12, 12, 12, 24, 12, 12, 12, 12, 12, 12, 12, 12, 12, 36,
	  12, 36, 12, 12, 12, 36, 12, 12, 12, 12, 12, 36, 12, 36, 12, 12, 12, 36, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
	};
	constexpr u32 UTF8_ACCEPT{0};
	constexpr u32 UTF8_REJECT{12};

	constexpr char32 REPLACEMENT_CHARACTER{0xFFFD}; // U+FFFD,  0xEF 0xBF 0xBD,  (239, 191, 189) REPLACEMENT CHARACTER

	struct decode_result
	{
		char32 codepoint{};
		u32    bytes_consumed{};
	};

	[[nodiscard]] constexpr auto u8_at(std::span<const u8> s, usize i) -> u8 { return static_cast<u8>(s[i]); }

	//

	constexpr u32 accept = 2;
	constexpr u32 sync   = 16;

	constexpr std::array<u32, 256> table_dfa = []
	{
		std::array<u32, 256> t{};
		auto                 fill = [&](usize lo, usize hi, u32 v)
		{
			for (usize i = lo; i <= hi; ++i)
				t[i] = v;
		};

		fill(0x00, 0x7F, 0xCAE2'BB8A);
		fill(0x80, 0x8F, 0xAEF0'5F22);
		fill(0x90, 0x9F, 0xBFF0'5F22);
		fill(0xA0, 0xBF, 0xBF90'5F22);
		fill(0xC0, 0xC1, 0xC631'8CBB);
		fill(0xC2, 0xDF, 0xCB8D'C637);
		fill(0xE0, 0xE0, 0xC656'5DD9);
		fill(0xE1, 0xEC, 0xC8C7'771D);
		fill(0xED, 0xED, 0xC633'18CC);
		fill(0xEE, 0xEF, 0xC8C7'771D);
		fill(0xF0, 0xF0, 0xCBBA'EEEB);
		fill(0xF1, 0xF3, 0xC8C9'7725);
		fill(0xF4, 0xF4, 0xC654'6551);
		fill(0xF5, 0xFF, 0xC631'8CBB);
		return t;
	}();

	[[nodiscard]] constexpr auto transitions(u8 b) noexcept -> u32
	{
		if (b <= 0x7F)
			return 0xCAE2'BB8A;
		if (b <= 0x8F)
			return 0xAEF0'5F22;
		if (b <= 0x9F)
			return 0xBFF0'5F22;
		if (b <= 0xBF)
			return 0xBF90'5F22;
		if (b <= 0xC1)
			return 0xC631'8CBB; // C0-C1 invalid
		if (b <= 0xDF)
			return 0xCB8D'C637;
		if (b == 0xE0)
			return 0xC656'5DD9;
		if (b == 0xED)
			return 0xC633'18CC;
		if (b <= 0xEF)
			return 0xC8C7'771D; // E1-EC, EE-EF
		if (b == 0xF0)
			return 0xCBBA'EEEB;
		if (b <= 0xF3)
			return 0xC8C9'7725; // F1-F3
		if (b == 0xF4)
			return 0xC654'6551;
		return 0xC631'8CBB;     // F5-FF invalid
	}

	[[nodiscard]] constexpr auto assemble(std::span<const u8> seq) noexcept -> char32
	{
		char32 cp = seq[0] & (0xFFu >> (seq.size() + 1)); // 2 -> 0x1F, 3 -> 0x0F, 4 -> 0x07
		for (const u8 b : seq.subspan(1))
			cp = (cp << 6) | (b & 0x3Fu);
		return cp;
	}

	//[[nodiscard]] constexpr auto step(u32 s, u8 b) noexcept -> u32 { return transitions(b) >> (s & 31); }

	[[nodiscard]] constexpr auto step(u32 s, u8 b) noexcept -> u32 { return table_dfa[b] >> (s & 31); }

	[[nodiscard]] constexpr auto is_error(u32 s) noexcept -> bool { return ((0x4459'A285u >> (s & 31)) & 1) == 0; }

	[[nodiscard]] constexpr auto partial(u32 s) noexcept -> u32 { return (0x9228'3845u >> ((s + 12) & 31)) & 3; }


} // namespace deckard::utf8

export namespace deckard::utf8
{
	[[nodiscard]] constexpr auto decode_unchecked_new(std::span<const u8> buf, usize index) noexcept -> decode_result
	{
		// precondition: index < buf.size()
		if (buf[index] < 0x80)
			return {buf[index], 1};

		u32 state = utf8::accept;
		for (usize i = index; i < buf.size(); ++i)
		{
			const u32 next = utf8::step(state, buf[i]);

			if (utf8::is_error(next)) // bad byte is not consumed
				return {REPLACEMENT_CHARACTER, static_cast<u32>(std::max<usize>(i - index, 1))};

			state = next;
			if ((state & 31) == utf8::accept)
				return {assemble(buf.subspan(index, i - index + 1)), static_cast<u32>(i - index + 1)};
		}
		return {REPLACEMENT_CHARACTER, static_cast<u32>(buf.size() - index)}; // truncated
	}
	decode_result decode_unchecked(std::span<const u8> buffer, usize index) noexcept
	{
		u8 byte = u8_at(buffer, index);
		if (byte < 0x80)
			return {byte, 1};

		u32 state     = 0;
		u32 codepoint = 0;

		u32 type  = utf8_table[byte];
		codepoint = (0xFFu >> type) & byte;
		state     = utf8_table[256 + state + type];

		if (state == UTF8_REJECT)
			return {REPLACEMENT_CHARACTER, 1}; // invalid lead byte

		u32 bytes_consumed = 1;
		for (index += 1; index < buffer.size(); ++index)
		{
			byte = u8_at(buffer, index);
			++bytes_consumed;

			type      = utf8_table[byte];
			codepoint = (byte & 0x3Fu) | (codepoint << 6);
			state     = utf8_table[256 + state + type];

			if (state == UTF8_ACCEPT)
				return {codepoint, bytes_consumed};
			if (state == UTF8_REJECT)
				return {REPLACEMENT_CHARACTER, 1};
		}

		// Incomplete sequence
		return {REPLACEMENT_CHARACTER, bytes_consumed};
	}


	auto decode(std::span<const u8> buffer, usize index) noexcept -> std::optional<decode_result>
	{
		if (index >= buffer.size())
			return std::nullopt;
		return decode_unchecked(buffer, index);
	}

	std::generator<char32> yield_codepoints(std::span<const u8> buffer)
	{
		usize i = 0;
		while (i < buffer.size())
		{
			auto [codepoint, bytes_consumed] = decode_unchecked(buffer, i);
			co_yield codepoint;
			i += bytes_consumed;
		}
	}

	export usize grapheme_count(std::span<const u8> buffer)
	{

		usize count = 0;

		bool prev_was_ZWJ      = false;
		bool prev_was_regional = false;
		bool in_regional_pair  = false;

		usize i = 0;
		while (i < buffer.size())
		{
			auto [cp, consumed] = utf8::decode_unchecked(buffer, i);
			i += consumed;

			const bool is_extend = is_variation_selector(cp) or is_skintone_modifier(cp) or is_zero_width_non_joiner(cp)
								   or is_combining_mark(cp) or is_spacing_mark(cp) or is_tag_character(cp);


			if (count == 0)
			{
				++count;
			}
			else if (prev_was_ZWJ and is_extended_pictographic(cp))
			{
				// continue cluster
			}
			else if (is_zero_width_joiner(cp) or is_extend) // GB9: Extend or ZWJ never breaks (continues current cluster)
			{
				// continue cluster
			}
			else if (is_regional_indicator(cp)) // GB12/GB13: Regional Indicators pair up
			{
				if (prev_was_regional and not in_regional_pair)
				{
					// second RI completes the flag — continue cluster
					in_regional_pair = true;
				}
				else
				{
					// either first RI, or third RI (starts fresh flag cluster)
					++count;
					in_regional_pair = false;
				}
			}
			// Everything else: new cluster
			else
			{
				++count;
				in_regional_pair = false;
			}

			prev_was_ZWJ      = is_zero_width_joiner(cp);
			prev_was_regional = is_regional_indicator(cp);
			if (not is_regional_indicator(cp))
				in_regional_pair = false;
		}

		return count;
	}

	std::optional<usize> length(std::span<const u8> buffer)
	{
		if (buffer.empty())
			return 0uz;

		usize i = 0;
		usize len{};

		while (i < buffer.size())
		{
			auto c         = u8_at(buffer, i);
			u32  codepoint = 0;

			if (utf8::is_single_byte(c))
			{
				i += 1;
				codepoint = c;
			}
			else if (utf8::is_two_byte_codepoint(c))
			{
				if (i + 1 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1)))
				{
					log::println("Invalid or missing continuation byte at offset {}", i);
					return std::nullopt;
				}

				codepoint = (((c & 0x1F) << 6) | (u8_at(buffer, i + 1) & 0x3F));
				if (codepoint < 0x80)
				{
					log::println("Overlong 2-byte encoding at offset {}", i);
					return std::nullopt;
				}

				i += 2;
			}
			else if (utf8::is_three_byte_codepoint(c))
			{
				if (i + 2 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 2)))
				{
					log::println("Invalid or missing continuation byte at offset {}", i);
					return std::nullopt;
				}

				codepoint = (((c & 0x0F) << 12) | ((u8_at(buffer, i + 1) & 0x3F) << 6) | (u8_at(buffer, i + 2) & 0x3F));
				if (codepoint < 0x800)
				{
					log::println("Overlong 3-byte encoding at offset {}", i);
					return std::nullopt;
				}

				if (codepoint >= 0xD800 and codepoint <= 0xDFFF)
				{
					log::println("UTF-8 encoded surrogate pair at offset {}", i);
					return std::nullopt;
				}

				i += 3;
			}
			else if (utf8::is_four_byte_codepoint(c))
			{
				if (i + 3 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 2))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 3)))
				{
					log::println("Invalid or missing continuation byte at offset {}", i);
					return std::nullopt;
				}

				codepoint = (((c & 0x07) << 18) | ((u8_at(buffer, i + 1) & 0x3F) << 12)
							 | ((u8_at(buffer, i + 2) & 0x3F) << 6) | (u8_at(buffer, i + 3) & 0x3F));

				if (codepoint < 0x1'0000)
				{
					log::println("Overlong 4-byte encoding at offset {}", i);
					return std::nullopt;
				}

				if (codepoint > 0x10'FFFF)
				{
					log::println("Codepoint beyond U+10FFFF at offset {}", i);
					return std::nullopt;
				}

				i += 4;
			}
			else
			{
				log::println("Invalid leading byte at offset {}", i);
				return std::nullopt;
			}

			++len;
		}

		return std::optional<usize>{len};
	}

	std::optional<usize> length(std::string_view buffer) { return length(to_span(buffer)); }

	std::expected<void, std::string> valid(std::span<const u8> buffer)
	{
		auto location_at_index = [&](const usize index)
		{
			usize line   = 1;
			usize column = 1;
			for (usize pos = 0; pos < index and pos < buffer.size(); pos++)
			{
				if (u8_at(buffer, pos) == static_cast<u8>('\n'))
				{
					line += 1;
					column = 1;
				}
				else
				{
					column += 1;
				}
			}
			return std::pair{line, column};
		};

		usize i = 0;
		while (i < buffer.size())
		{
			auto c         = u8_at(buffer, i);
			u32  codepoint = 0;

			if (utf8::is_single_byte(c))
			{
				i += 1;
				codepoint = c;
			}
			else if (utf8::is_two_byte_codepoint(c))
			{
				if (i + 1 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1)))
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(
					  std::format("Invalid or missing continuation byte at line {}, column {}", line, column));
				}

				codepoint = (((c & 0x1F) << 6) | (u8_at(buffer, i + 1) & 0x3F));
				if (codepoint < 0x80)
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(std::format("Overlong 2-byte encoding at line {}, column {}", line, column));
				}

				i += 2;
			}
			else if (utf8::is_three_byte_codepoint(c))
			{
				if (i + 2 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 2)))
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(
					  std::format("Invalid or missing continuation byte at line {}, column {}", line, column));
				}

				codepoint = (((c & 0x0F) << 12) | ((u8_at(buffer, i + 1) & 0x3F) << 6) | (u8_at(buffer, i + 2) & 0x3F));
				if (codepoint < 0x800)
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(std::format("Overlong 3-byte encoding at line {}, column {}", line, column));
				}

				if (codepoint >= 0xD800 and codepoint <= 0xDFFF)
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(std::format("UTF-8 encoded surrogate pair at line {}, column {}", line, column));
				}

				i += 3;
			}
			else if (utf8::is_four_byte_codepoint(c))
			{
				if (i + 3 >= buffer.size() or not utf8::is_continuation_byte(u8_at(buffer, i + 1))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 2))
					or not utf8::is_continuation_byte(u8_at(buffer, i + 3)))
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(
					  std::format("Invalid or missing continuation byte at line {}, column {}", line, column));
				}

				codepoint = (((c & 0x07) << 18) | ((u8_at(buffer, i + 1) & 0x3F) << 12)
							 | ((u8_at(buffer, i + 2) & 0x3F) << 6) | (u8_at(buffer, i + 3) & 0x3F));

				if (codepoint < 0x1'0000)
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(std::format("Overlong 4-byte encoding at line {}, column {}", line, column));
				}

				if (codepoint > 0x10'FFFF)
				{
					auto [line, column] = location_at_index(i);
					return std::unexpected(std::format("Codepoint beyond U+10FFFF at line {}, column {}", line, column));
				}

				i += 4;
			}
			else
			{
				auto [line, column] = location_at_index(i);
				return std::unexpected(std::format("Invalid leading byte at line {}, column {}", line, column));
			}
		}
		return {};
	}

	bool is_valid(std::string_view buffer)
	{
		auto ret = valid(to_span(buffer));

		return ret.has_value() == true;
	}

	char32 decode_codepoint(std::span<const u8> buffer, u32 index = 0)
	{
		assert::check(index < buffer.size(), "Index out-of-bounds");

		if (index >= buffer.size())
			return REPLACEMENT_CHARACTER;

		u32 state     = 0;
		u32 codepoint = 0;
		for (; index < buffer.size(); index++)
		{
			u8        byte = u8_at(buffer, index);
			const u32 type = utf8_table[byte];
			codepoint      = state ? (byte & 0x3Fu) | (codepoint << 6) : (0xFFu >> type) & byte;
			state          = utf8_table[256 + state + type];
			if (state == 0)
				return codepoint;
			else if (state == UTF8_REJECT)
				return REPLACEMENT_CHARACTER;
		}
		return REPLACEMENT_CHARACTER;
	}

	char32 decode_codepoint(std::string_view buffer) { return decode_codepoint(to_span(buffer)); }


} // namespace deckard::utf8

#include "str.h"
#include "mem.h" // mem_copy

/*
 * Helpers
 */

static b32 ascii_digit_value_for_base(u8 c, u32 base, u32* value)
{
	ASSERT(base <= 36);

	if(ascii_is_digit(c))
	{
		*value = c - '0';

		return *value < base;
	}

	if(ascii_is_alpha(c))
	{
		*value = ascii_upper(c) - 'A' + 10;

		return *value < base;
	}

	return false;
}

/*
 * String interface
 */

b32 CALL ascii_is_digit_for_base(u32 c, u32 base)
{
	ASSERT(base <= 36);

	if(ascii_is_digit(c))
		return c - '0' < base;

	if(ascii_is_alpha(c))
		return ascii_upper(c) - 'A' + 10 < base;

	return false;
}

u8* CALL str_push_raw(StrBuf* buffer, usize size)
{
	u8* result = NULL;

	if(buffer->size - buffer->used >= size)
	{
		result = buffer->data + buffer->used;
		buffer->used += size;
	}

	return result;
}

Str CALL str_push(StrBuf* buffer, Str str)
{
	usize pushSize = buffer->size - buffer->used;
	pushSize = MIN(str.len, pushSize);
	ASSERT(pushSize == str.len);

	mem_copy(buffer->data + buffer->used, str.data, pushSize);
	buffer->used += pushSize;

	return make_str(buffer->data + buffer->used - pushSize, pushSize);
}

void CALL str_clear(StrBuf* buffer)
{
	buffer->used = 0;
}

usize CALL cstr_len(const char* str)
{
	const char* p = str;

	while(*p)
		++p;

	return (usize)(p - str);
}

Str CALL str_from_cstr(const char* cStr)
{
	Str result;
	result.data = (const u8*)cStr;
	result.len  = cstr_len(cStr);
	return result;
}

Str CALL str_mid(Str str, usize first, usize count)
{
	if(first >= str.len)
		return make_str(str.data + str.len, 0);

	str.data += first;
	str.len   = str.len - first;
	str.len   = MIN(str.len, count);

	return str;
}

Str CALL str_left(Str str, usize count)
{
	str.len = MIN(str.len, count);
	return str;
}

Str CALL str_right(Str str, usize count)
{
	const usize len = MIN(str.len, count);
	str.data += str.len - len;
	str.len   = len;
	return str;
}

Str CALL str_ltrim(Str str)
{
	while(str.len > 0 && ascii_is_space(*str.data))
	{
		++str.data;
		--str.len;
	}

	return str;
}

Str CALL str_rtrim(Str str)
{
	while(str.len > 0 && ascii_is_space(str.data[str.len - 1]))
		--str.len;

	return str;
}

Str CALL str_trim(Str str)
{
	return str_rtrim(str_ltrim(str));
}

i32 CALL str_cmp(Str s1, Str s2)
{
	i32 result = 0;

	for(usize i = 0; i < MIN(s1.len, s2.len); ++i)
	{
		if(s1.data[i] != s2.data[i])
		{
			result = s1.data[i] - s2.data[i];
			break;
		}
	}

	if(result == 0)
	{
		if(s1.len > s2.len)
			result = 1;
		else if(s1.len < s2.len)
			result = -1;
	}

	return result;
}

i32 CALL str_icmp(Str s1, Str s2)
{
	i32 result  = 0;
	u32 s1Index = 0;
	u32 s2Index = 0;

	for(;;)
	{
		if(s1Index >= s1.len || s2Index >= s2.len)
			break;

		u32 lower1 = latin1_lower(utf8_decode(s1.data + s1Index));
		u32 lower2 = latin1_lower(utf8_decode(s2.data + s2Index));

		if(lower1 != lower2)
		{
			result = (i32)lower1 - (i32)lower2;
			break;
		}

		s1Index += utf8_char_size(s1.data[s1Index]);
		s2Index += utf8_char_size(s2.data[s2Index]);
	}

	if(result == 0)
	{
		if(s1.len > s2.len)
			result = 1;
		else if(s1.len < s2.len)
			result = -1;
	}

	return result;
}

b32 CALL str_eq(Str s1, Str s2)
{
	return s1.len == s2.len && str_cmp(s1, s2) == 0;
}

b32 CALL str_ieq(Str s1, Str s2)
{
	return s1.len == s2.len && str_icmp(s1, s2) == 0;
}

b32 CALL str_prefix(Str str, Str prefix)
{
	return prefix.len <= str.len && str_eq(str_left(str, prefix.len), prefix);
}

b32 CALL str_iprefix(Str str, Str prefix)
{
	return prefix.len <= str.len && str_ieq(str_left(str, prefix.len), prefix);
}

b32 CALL str_suffix(Str str, Str suffix)
{
	return suffix.len <= str.len && str_eq(str_right(str, suffix.len), suffix);
}

b32 CALL str_isuffix(Str str, Str suffix)
{
	return suffix.len <= str.len && str_ieq(str_right(str, suffix.len), suffix);
}

b32 CALL str_contains(Str s1, Str s2)
{
	return str_find(s1, s2) >= 0;
}

b32 CALL str_icontains(Str s1, Str s2)
{
	return str_ifind(s1, s2) >= 0;
}

isize CALL str_find(Str haystack, Str needle)
{
	if(needle.len > haystack.len)
		return INVALID_INDEX;

	if(needle.len == 0)
		return 0;

	const u8 first = needle.data[0];
	const u8 last  = needle.data[needle.len - 1];

	for(usize i = 0; i <= haystack.len - needle.len; i += utf8_char_size(*(haystack.data + i)))
	{
		if(haystack.data[i] == first &&
		   (needle.len == 1 || (haystack.data[i + needle.len - 1] == last &&
		                        (needle.len == 2 || str_eq(needle, make_str(haystack.data + i, needle.len))))
		  ))
		{
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

isize CALL str_ifind(Str haystack, Str needle)
{
	if(needle.len > haystack.len)
		return INVALID_INDEX;

	if(needle.len == 0)
		return 0;

	const u32 first = latin1_lower(utf8_decode(needle.data));
	const u32 last  = latin1_lower(utf8_decode(needle.data + needle.len - 1));

	for(usize i = 0; i <= haystack.len - needle.len; i += utf8_char_size(*(haystack.data + i)))
	{
		if(latin1_lower(utf8_decode(haystack.data + i)) == first &&
		   (needle.len == 1 || (latin1_lower(utf8_decode(haystack.data + i + needle.len - 1)) == last &&
		                        (needle.len == 2 || str_ieq(needle, make_str(haystack.data + i, needle.len))))
		  ))
		{
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

Str CALL str_upper(Str str, StrBuf* buffer)
{
	u8*   data     = buffer->data + buffer->used;
	usize length   = 0;
	u8    utf8Char[4];
	u32   charSize;

	for(usize i = 0; i < str.len; i += charSize)
	{
		charSize = utf8_encode(latin1_upper(utf8_decode(str.data + i)), utf8Char);

		if(buffer->used + charSize >= buffer->size)
			break;

		for(usize c = 0; c < charSize; ++c)
			buffer->data[length + c] = utf8Char[c];

		length       += charSize;
		buffer->used += charSize;
	}

	return make_str(data, length);
}

Str CALL str_lower(Str str, StrBuf* buffer)
{
	u8*   data     = buffer->data + buffer->used;
	usize length   = 0;
	u8    utf8Char[4];
	u32   charSize;

	for(usize i = 0; i < str.len; i += charSize)
	{
		charSize = utf8_encode(latin1_lower(utf8_decode(str.data + i)), utf8Char);

		if(buffer->used + charSize >= buffer->size)
			break;

		for(usize c = 0; c < charSize; ++c)
			buffer->data[length + c] = utf8Char[c];

		length       += charSize;
		buffer->used += charSize;
	}

	return make_str(data, length);
}

Str CALL str_cat(Str s1, Str s2, StrBuf* buffer)
{
	usize copySize;
	usize resultSize;

	if(s1.data != buffer->data + buffer->used - s1.len)
	{
		copySize = buffer->size - buffer->used;
		copySize = MIN(s1.len, copySize);
		mem_copy(buffer->data + buffer->used, s1.data, copySize);
		buffer->used += copySize;
		resultSize = copySize;
	}
	else
	{
		resultSize = s1.len;
	}

	copySize = buffer->size - buffer->used;
	copySize = MIN(s2.len, copySize);
	mem_copy(buffer->data + buffer->used, s2.data, copySize);
	buffer->used += copySize;
	resultSize += copySize;

	return make_str(buffer->data + buffer->used - resultSize, resultSize);
}

Str CALL str_replace(Str pattern, Str replacement, Str str, StrBuf* buffer)
{
	if(pattern.len == 0)
		return str_push(buffer, str);

	Str result = make_str(buffer->data + buffer->used, 0);

	for(isize index = str_find(str, pattern); index >= 0; index = str_find(str, pattern))
	{
		result.len += str_push(buffer, str_left(str, (usize)index)).len;
		result.len += str_push(buffer, replacement).len;
		str = str_right(str, str.len - (usize)index - pattern.len);
	}

	result.len += str_push(buffer, str).len;

	return result;
}

Str CALL str_ireplace(Str pattern, Str replacement, Str str, StrBuf* buffer)
{
	if(pattern.len == 0)
		return str_push(buffer, str);

	Str result = make_str(buffer->data + buffer->used, 0);

	for(isize index = str_ifind(str, pattern); index >= 0; index = str_ifind(str, pattern))
	{
		result.len += str_push(buffer, str_left(str, (usize)index)).len;
		result.len += str_push(buffer, replacement).len;
		str = str_right(str, str.len - (usize)index - pattern.len);
	}

	result.len += str_push(buffer, str).len;

	return result;
}

Str CALL str_escape(Str str, StrBuf* buffer)
{
	usize bufferSize = buffer->size - buffer->used;

	bufferSize = MIN(bufferSize, str.len);

	u8*   dest      = str_push_raw(buffer, bufferSize);
	usize destIndex = 0;
	u32   extraChars = 0;

	for(usize i = 0; i < str.len; ++i)
	{
		u8 ch;

		switch(str.data[i])
		{
		case 0x0:
			ch = '0';
			break;
		case 0x7:
			ch = 'a';
			break;
		case 0x8:
			ch = 'b';
			break;
		case 0x9:
			ch = 't';
			break;
		case 0xa:
			ch = 'n';
			break;
		case 0xb:
			ch = 'v';
			break;
		case 0xc:
			ch = 'f';
			break;
		case 0xd:
			ch = 'r';
			break;
		case 0x1b:
			ch = 'e';
			break;
		case 0x22:
			ch = '\"';
			break;
		case 0x27:
			ch = '\'';
			break;
		case 0x5c:
			ch = '\\';
			break;
		default:
			ch = 0;
		}

		if(destIndex + !!ch >= bufferSize)
		{
			if(extraChars == 0 || !str_push_raw(buffer, extraChars))
				break; // Ran out of space in the buffer so just return

			bufferSize += extraChars;
			extraChars  = 0;
		}

		if(ch)
		{
			dest[destIndex] = '\\';
			dest[destIndex + 1] = ch;
			destIndex += 2;
			++extraChars;
		}
		else
		{
			dest[destIndex] = str.data[i];
			++destIndex;
		}
	}

	return make_str(dest, destIndex);
}

Str CALL str_unescape(Str str, StrBuf* buffer)
{
	usize bufferSize = buffer->size - buffer->used;

	bufferSize = MIN(bufferSize, str.len);

	u8*   dest      = str_push_raw(buffer, bufferSize);
	usize destIndex = 0;

	for(usize i = 0; i < str.len; ++i)
	{
		u8  chars[4];
		u32 charCount = 1; // This will almost always be the case unless overridden by the assignment to the result of CodepointToUtf8

		if(str.data[i] == '\\' && i + 1 < str.len)
		{
			++i; // Skip '\'

			switch(str.data[i])
			{
			case '0':
			case '1':
			case '2':
			case '3':
			case '4':
			case '5':
			case '6':
			case '7':
				{
					u32 digitValue = 0;
					u32 charValue  = 0;
					u32 maxDigits  = 3;

					while(maxDigits > 0 && i < str.len && ascii_digit_value_for_base(str.data[i], 8, &digitValue))
					{
						charValue *= 8;
						charValue += digitValue;
						++i;
						--maxDigits;
					}

					chars[0] = (u8)charValue;
					break;
				}
			case 'a':
				chars[0] = 0x7;
				break;
			case 'b':
				chars[0] = 0x8;
				break;
			case 't':
				chars[0] = 0x9;
				break;
			case 'n':
				chars[0] = 0xa;
				break;
			case 'v':
				chars[0] = 0xb;
				break;
			case 'f':
				chars[0] = 0xc;
				break;
			case 'r':
				chars[0] = 0xd;
				break;
			case 'e':
				chars[0] = 0x1b;
				break;
			case '\"':
				chars[0] = 0x22;
				break;
			case '\'':
				chars[0] = 0x27;
				break;
			case '\\':
				chars[0] = 0x5c;
				break;
			case 'x':
			{
					u32 digitValue;

					if(i + 1 < str.len && ascii_digit_value_for_base(str.data[i + 1], 16, &digitValue))
					{
						u32 charValue = 0;

						do
						{
							++i;
							charValue *= 16;
							charValue += digitValue;
						}
						while(i + 1 < str.len && ascii_digit_value_for_base(str.data[i + 1], 16, &digitValue));

						chars[0] = (u8)charValue;
					}
					else
					{
						chars[0] = str.data[i];
					}

					break;
				}
			case 'u':
			case 'U':
			{
					u32 digitValue;

					if(i + 1 < str.len && ascii_digit_value_for_base(str.data[i + 1], 16, &digitValue))
					{
						u32 remainingDigits = str.data[i] == 'u' ? 4 : 8;
						u32 codepoint = 0;

						do
						{
							++i;
							codepoint *= 16;
							codepoint += digitValue;
							--remainingDigits;
						}
						while(remainingDigits > 0 && i + 1 < str.len && ascii_digit_value_for_base(str.data[i + 1], 16, &digitValue));

						charCount = utf8_encode(codepoint, chars);
					}
					else
					{
						chars[0] = str.data[i];
					}

					break;
				}
			default:
				chars[0] = str.data[i];
			}
		}
		else
		{
			chars[0] = str.data[i];
		}

		if(destIndex + charCount - 1 >= bufferSize)
		{
			if(!str_push_raw(buffer, destIndex + charCount - bufferSize))
				break;
		}

		mem_copy(dest + destIndex, chars, charCount);
		destIndex += charCount;
	}

	return make_str(dest, destIndex);
}

Str CALL str_fmt(StrBuf* buffer, Str fmt, Str* args, u32 argCount)
{
	Str result = make_str(buffer->data + buffer->used, 0);

	for(isize index = str_find(fmt, STR("%")); index >= 0; index = str_find(fmt, STR("%")))
	{
		u32 digitCount = 0;

		if((usize)index + 1 < fmt.len && fmt.data[index + 1] == '%') // '%%' is expanded to a single '%'
		{
			++index;
			result.len += str_push(buffer, str_left(fmt, (usize)index)).len;
		}
		else
		{
			u32 argIndex = 0;

			for(usize i = (usize)index + 1; i < fmt.len && ascii_is_digit(fmt.data[i]); ++i)
			{
				argIndex *= 10;
				argIndex += fmt.data[i] - '0';
				++digitCount;
			}

			if(argIndex >= 1 && argIndex <= argCount)
			{
				result.len += str_push(buffer, str_left(fmt, (usize)index)).len;
				result.len += str_push(buffer, args[argIndex - 1]).len;
			}
			else
			{
				result.len += str_push(buffer, str_left(fmt, (usize)index + digitCount + 1)).len;
			}
		}

		fmt = str_right(fmt, fmt.len - (usize)index - digitCount - 1);
	}

	result.len += str_push(buffer, fmt).len;

	return result;
}

Str CALL str_fmt1(StrBuf* buffer, Str fmt, Str arg)
{
	return str_fmt(buffer, fmt, &arg, 1);
}

Str CALL str_fmt2(StrBuf* buffer, Str fmt, Str arg1, Str arg2)
{
	Str args[2];
	args[0] = arg1;
	args[1] = arg2;
	return str_fmt(buffer, fmt, args, 2);
}

Str CALL str_fmt3(StrBuf* buffer, Str fmt, Str arg1, Str arg2, Str arg3)
{
	Str args[3];
	args[0] = arg1;
	args[1] = arg2;
	args[2] = arg3;
	return str_fmt(buffer, fmt, args, 3);
}

Str CALL str_fmt4(StrBuf* buffer, Str fmt, Str arg1, Str arg2, Str arg3, Str arg4)
{
	Str args[4];
	args[0] = arg1;
	args[1] = arg2;
	args[2] = arg3;
	args[3] = arg4;
	return str_fmt(buffer, fmt, args, 4);
}

// Hash function from https://stackoverflow.com/a/7666577/5257359
// Good enough for now...

u32 CALL str_hash(Str str)
{
	u32 hash = 5381;

	for(usize i = 0; i < str.len; ++i)
		hash = ((hash << 5) + hash) + str.data[i];

	return hash;
}

u32 CALL str_ihash(Str str)
{
	u32 hash = 5381;

	for(usize i = 0; i < str.len; i += utf8_char_size(str.data[i]))
		hash = ((hash << 5) + hash) + latin1_lower(utf8_decode(str.data + i));

	return hash;
}

Str CALL path_ext(Str path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path.data[i - 1] == '.')
			return make_str(path.data + i, path.len - i);

		if(path_is_sep(path.data[i - 1]))
			break;
	}

	return make_str(path.data + path.len, 0);
}

Str CALL path_filename(Str path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path_is_sep(path.data[i - 1]))
			return make_str(path.data + i, path.len - i);
	}

	return path;
}

Str CALL path_strip_ext(Str path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path.data[i - 1] == '.')
			return make_str(path.data, i - 1);

		if(path_is_sep(path.data[i - 1]))
			break;
	}

	return path;
}

Str CALL path_dir(Str path)
{
	for(usize i = path.len; i > 0; --i)
	{
		if(path_is_sep(path.data[i - 1]))
			return make_str(path.data, i);
	}

	return make_str(path.data, 0);
}

Str CALL path_join(Str p1, Str p2, StrBuf* buffer)
{
	Str result;

	if(p1.len > 0 && !path_is_sep(p1.data[p1.len - 1]) && (p2.len == 0 || !path_is_sep(p2.data[0])))
	{
		result = str_cat(p1, STR("/"), buffer);
		result = str_cat(result, p2, buffer);
	}
	else if(p1.len > 0 && p2.len > 0 && path_is_sep(p1.data[p1.len - 1]) && path_is_sep(p2.data[0]))
	{
		result = str_cat(p1, str_right(p2, p2.len - 1), buffer);
	}
	else
	{
		result = str_cat(p1, p2, buffer);
	}

	return result;
}

static u64 str_to_u64_impl(Str str, u32 base, StrToNumErr* error, b32 isSigned)
{
	str = str_ltrim(str);

	if(str.len == 0)
	{
		if(error)
			*error = StrToNum_Syntax;

		return 0;
	}

	b32 isNegative = 0;

	if(*str.data == '-' || *str.data == '+')
	{
		isNegative = *str.data == '-';
		++str.data;
		--str.len;
		str = str_ltrim(str);

		if(str.len == 0)
		{
			if(error)
				*error = StrToNum_Syntax;

			return 0;
		}
	}

	if(base == 0)
	{
		if(str.len >= 2 && *str.data == '0')
		{
			// Detect base from prefix
			switch(latin1_lower(str.data[1]))
			{
			case 'x':
				base = 16;
				break;
			case 'o':
				base = 8;
				break;
			case 'b':
				base = 2;
				break;
			default:
				base = 10;
			}

			if(base != 10)
			{
				// Strip prefix if a valid one was found
				str.len -= 2;
				str.data += 2;
			}
		}
		else if(ascii_is_digit(*str.data))
		{
			base = 10;
		}
		else
		{
			if(error)
				*error = StrToNum_Syntax;

			return 0;
		}
	}
	else if(str.len >= 2 && str.data[0] == '0' &&
	        ((base == 16 && (str.data[1] == 'x' || str.data[1] == 'X')) ||
	         (base == 8 && (str.data[1] == 'o' || str.data[1] == 'O')) ||
	         (base == 2 && (str.data[1] == 'b' || str.data[1] == 'B'))))
	{
	  // Strip optional base prefix
		str.len -= 2;
		str.data += 2;
	}

	if(base < 2 || base > 36)
	{
		if(error)
			*error = StrToNum_InvalidBase;

		return 0;
	}

	u64 result = 0;
	u32 digitValue;

	while(str.len && ascii_digit_value_for_base(*str.data, base, &digitValue))
	{
		u64 overflowCheck = result;

		result *= base;

		if(result < overflowCheck)
		{
			if(error)
				*error = StrToNum_Overflow;

			return 0;
		}

		result += digitValue;

		if(isSigned && result > (u64)I64_MAX + isNegative)
		{
			if(error)
				*error = StrToNum_Overflow;

			return 0;
		}

		++str.data;
		--str.len;
	}

	if(isNegative)
		result = ~result + 1; // Same as -result but avoids compiler warning

	if(error)
		*error = StrToNum_NoError;

	return result;
}

i64 CALL str_to_i64(Str str, u32 base, StrToNumErr* error)
{
	return (i64)str_to_u64_impl(str, base, error, true);
}

u64 CALL str_to_u64(Str str, u32 base, StrToNumErr* error)
{
	return str_to_u64_impl(str, base, error, false);
}

f64 CALL str_to_f64(Str str, StrToNumErr* error)
{
	str = str_ltrim(str);

	if(str.len == 0)
	{
		if(error)
			*error = StrToNum_Syntax;

		return 0.0;
	}

	const b32 isSigned = str.data[0] == '-';

	if(isSigned)
	{
		++str.data;
		--str.len;
	}
	else if(str.data[0] == '+')
	{
		++str.data;
		--str.len;
	}

	str = str_ltrim(str);

	if(str.len == 0)
	{
		if(error)
			*error = StrToNum_Syntax;

		return 0.0;
	}

	if(str_ieq(str_left(str, 3), STR("inf")))
		return isSigned ? -INF : INF;

	if(str_ieq(str_left(str, 3), STR("nan")))
		return NAN;

	usize digitCount = 0;
	f64   result;

	while(digitCount < str.len && ascii_is_digit(str.data[digitCount]))
		++digitCount;

	StrToNumErr tempError;

	if(digitCount == 0 && str.data[0] == '.')
	{
		result = 0.0;
	}
	else
	{
		result = (f64)str_to_u64(str_left(str, digitCount), 10, &tempError);

		if(tempError != StrToNum_NoError)
		{
			if(error)
				*error = tempError;

			return 0.0;
		}
	}

	if(digitCount < str.len && str.data[digitCount] == '.')
	{
		str = str_right(str, str.len - digitCount - 1);

		digitCount = 0;

		while(digitCount < str.len && ascii_is_digit(str.data[digitCount]))
			++digitCount;

		if(digitCount > 0)
		{
			f64 fractionalPart = (f64)str_to_u64(str_left(str, digitCount), 10, &tempError);

			if(tempError != StrToNum_NoError)
			{
				if(error)
					*error = tempError;

				return 0.0;
			}

			for(u32 i = 0; i < digitCount; ++i)
				fractionalPart *= 0.1;

			result += fractionalPart;
		}
	}

	if(digitCount < str.len && (str.data[digitCount] == 'e' || str.data[digitCount] == 'E'))
	{
		str = str_right(str, str.len - digitCount - 1);

		i64 exponent = str_to_i64(str, 10, &tempError);

		if(tempError != StrToNum_NoError)
		{
			if(error)
				*error = tempError;

			return 0.0;
		}

		while(exponent > 0)
		{
			--exponent;
			result *= 10;
		}

		while(exponent < 0)
		{
			++exponent;
			result *= 0.1;
		}
	}

	if(isSigned)
		result = -result;

	if(error)
		*error = StrToNum_NoError;

	return result;
}

static Str str_from_u64_impl(u64 number, u32 base, StrBuf* buffer, b32 isSigned)
{
	ASSERT(base >= 2 && base <= 36);

	if(base < 2 || base > 36)
		return str_push(buffer, STR(""));

	u8  tempBuffer[65]; // Worst-case scenario: base 2 + sign = 65 chars
	u32 size = 0;

	do
	{
		const u64 remainder = number % base;
		number /= base;
		tempBuffer[ARRAY_COUNT(tempBuffer) - 1 - size] = (u8)"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[remainder];
		++size;
	}
	while(number > 0);

	if(isSigned)
	{
		tempBuffer[ARRAY_COUNT(tempBuffer) - 1 - size] = '-';
		++size;
	}

	Str    result       = {0};
	u8*    resultBuffer = str_push_raw(buffer, size);

	if(resultBuffer)
	{
		mem_copy(resultBuffer, &tempBuffer[ARRAY_COUNT(tempBuffer) - size], size);
		result = make_str(resultBuffer, size);
	}

	return result;
}

Str CALL str_from_i64(i64 number, u32 base, StrBuf* buffer)
{
	const b32 isSigned = number < 0;
	return str_from_u64_impl(isSigned ? (u64)-number : (u64)number, base, buffer, isSigned);
}

Str CALL str_from_u64(u64 number, u32 base, StrBuf* buffer)
{
	return str_from_u64_impl(number, base, buffer, false);
}

Str CALL str_from_f64(f64 number, u32 precision, StrBuf* buffer)
{
	// Avoid f64 to u64 conversion on windows x86 which requires __ftoul2_legacy to be defined by using u32 as the max type
#if defined(OS_WINDOWS) && defined(ARCH_X86)
	typedef u32 max_int_type;
	const   u32 maxIntValue = U32_MAX;
#else
	typedef u64 max_int_type;
	const   u64 maxIntValue = U64_MAX;
#endif

	if(IS_NAN(number))
		return str_push(buffer, STR("nan"));

	b32 isSigned = false;

	if(number < 0)
	{
		isSigned = true;
		number = -number;
	}

	// Not correct but it is just assumed that all floats are < U64_MAX which they are in pretty much any real use case
	if(number > (f64)maxIntValue)
		return str_push(buffer, isSigned ? STR("-inf") : STR("inf"));

	Str result = make_str(buffer->data, 0);

	if(isSigned)
		result.len += str_push(buffer, STR("-")).len;

	result.len += str_from_u64((max_int_type)number, 10, buffer).len;

	if(precision > 0)
	{
		f64 fractionalPart = number - (f64)(max_int_type)number;

		precision = MIN(precision, 20); // 20 is the max length of U64

		while(precision > 0 && fractionalPart * 10 < (f64)maxIntValue)
		{
			fractionalPart *= 10;
			--precision;
		}

		result.len += str_push(buffer, STR(".")).len;
		result.len += str_from_u64((max_int_type)fractionalPart, 10, buffer).len;
	}

	return result;
}

u32 CALL utf8_decode(const u8* ch)
{
	u32 size = utf8_char_size(*ch);
	u32 result;

	switch(size)
	{
	case 1:
		result = *ch;
		break;
	case 2:
		result = (u32)((ch[0] & 0x1F) << 6 | (ch[1] & 0x3F));
		break;
	case 3:
		result = (u32)((ch[0] & 0xF) << 12 | (ch[1] & 0x3F) << 6 | (ch[2] & 0x3F));
		break;
	case 4:
		result = (u32)((ch[0] & 0x7) << 18 | (ch[1] & 0x3F) << 12 | (ch[2] & 0x3F) << 6 | (ch[3] & 0x3F));
		break;
	default:
		result = '?';
	}

	return result;
}

u32 CALL utf8_encode(u32 codepoint, u8* buffer)
{
	u32 size;

	if(codepoint < 0x80)
	{
		buffer[0] = (u8)codepoint;
		size = 1;
	}
	else if(codepoint < 0x800)
	{
		buffer[0] = (u8)(0xC0 | ((codepoint >> 6) & 0x1F));
		buffer[1] = (u8)(0x80 | (codepoint & 0x3F));
		size = 2;
	}
	else if(codepoint < 0x10000)
	{
		buffer[0] = (u8)(0xE0 | ((codepoint >> 12) & 0xF));
		buffer[1] = (u8)(0x80 | ((codepoint >> 6) & 0x3F));
		buffer[2] = (u8)(0x80 | (codepoint & 0x3F));
		size = 3;
	}
	else if(codepoint < 0x200000)
	{
		buffer[0] = (u8)(0xF0 | ((codepoint >> 18) & 0x7));
		buffer[1] = (u8)(0x80 | ((codepoint >> 12) & 0x3F));
		buffer[2] = (u8)(0x80 | ((codepoint >> 6) & 0x3F));
		buffer[3] = (u8)(0x80 | (codepoint & 0x3F));
		size = 4;
	}
	else
	{
		buffer[0] = '?';
		size = 1;
	}

	return size;
}

# khy/JsonRead.h

For readers that answer false and why. The JSON library throws where a field is of the wrong kind ("delay": "soon"), so a file with one wrong field ended the program instead of being refused with a reason. Such a reader's body is a try, and: } catch (const std::exception& e) { return jsonread::refused(error, e); } Always false; `error` (may be null) becomes the reason, without the library's own "[json.exception...]" in front.

- `inline bool refused(std::string* error, const std::exception& e)`: For readers that answer false and why. The JSON library throws where a field is of the wrong kind ("delay": "soon"), so a file with one wrong field ended the program instead of being refused with a reason. Such a reader's body is a try, and: } catch (const std::exception& e) { return jsonread::refused(error, e); } Always false; `error` (may be null) becomes the reason, without the library's own "[json.exception...]" in front.
- `std::string text(const Json& object, const char* key, const std::string& fallback = {})`: The text at `key`, or `fallback` where there is none or it is of another kind: for lists that skip what is damaged.

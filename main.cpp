#include <charconv>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr char kSoh = '\x01';

struct FixField {
    int tag;
    std::string_view value;
};

struct ParseResult {
    std::vector<FixField> fields;
    std::optional<int> body_length;
    std::optional<int> checksum;
    bool checksum_valid = false;
};

class FixMessageParser {
public:
    explicit FixMessageParser(std::string_view message) : message_(message) {}

    ParseResult parse() const {
        ParseResult result;
        result.fields.reserve(32);

        if (message_.empty()) {
            return result;
        }

        std::size_t token_begin = 0;
        std::size_t checksum_token_begin = std::string_view::npos;

        for (std::size_t i = 0; i <= message_.size(); ++i) {
            if (i == message_.size() || isFieldDelimiter(message_[i])) {
                if (i > token_begin) {
                    const std::string_view token = message_.substr(token_begin, i - token_begin);
                    if (token.size() >= 3 && token[0] == '1' && token[1] == '0' && token[2] == '=') {
                        checksum_token_begin = token_begin;
                    }
                    parseToken(token, result.fields);
                }
                token_begin = i + 1;
            }
        }

        for (const auto& field : result.fields) {
            if (field.tag == 9) {
                int parsed = 0;
                if (parseInteger(field.value, parsed)) {
                    result.body_length = parsed;
                }
            }
            if (field.tag == 10) {
                int parsed = 0;
                if (parseInteger(field.value, parsed)) {
                    result.checksum = parsed;
                }
            }
        }

        if (checksum_token_begin != std::string_view::npos) {
            result.checksum_valid = validateChecksum(checksum_token_begin, result.checksum.value_or(0));
        }

        return result;
    }

    static std::optional<std::string_view> findValue(const std::vector<FixField>& fields, int tag) {
        for (const auto& field : fields) {
            if (field.tag == tag) {
                return field.value;
            }
        }
        return std::nullopt;
    }

private:
    static bool isFieldDelimiter(char ch) {
        return ch == kSoh || ch == '|';
    }

    static std::string_view trim(std::string_view text) {
        std::size_t begin = 0;
        while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) {
            ++begin;
        }

        std::size_t end = text.size();
        while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) {
            --end;
        }

        return text.substr(begin, end - begin);
    }

    static bool parseInteger(std::string_view text, int& out) {
        if (text.empty()) {
            return false;
        }

        const auto* begin = text.data();
        const auto* end = begin + text.size();
        const auto [ptr, ec] = std::from_chars(begin, end, out);
        return ec == std::errc{} && ptr == end;
    }

    static void parseToken(std::string_view token, std::vector<FixField>& fields) {
        const std::string_view trimmed = trim(token);
        if (trimmed.empty()) {
            return;
        }

        const std::size_t separator = trimmed.find('=');
        if (separator == std::string_view::npos || separator == 0) {
            return;
        }

        const std::string_view tag_text = trimmed.substr(0, separator);
        const std::string_view value_text = trimmed.substr(separator + 1);

        int tag = 0;
        if (!parseInteger(tag_text, tag)) {
            return;
        }

        fields.push_back(FixField{tag, value_text});
    }

    bool validateChecksum(std::size_t checksum_token_begin, int parsed_checksum) const {
        if (checksum_token_begin >= message_.size()) {
            return false;
        }

        std::size_t sum = 0;
        for (std::size_t i = 0; i < checksum_token_begin; ++i) {
            sum = (sum + static_cast<unsigned char>(message_[i])) % 256;
        }

        return static_cast<int>(sum) == parsed_checksum;
    }

    std::string_view message_;
};

std::string readFile(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Unable to open file: " + path);
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

std::vector<std::string> extractMessages(std::string_view content) {
    std::vector<std::string> messages;

    std::size_t start = 0;
    while (start < content.size()) {
        const std::size_t line_end = content.find('\n', start);
        const std::size_t segment_end = line_end == std::string_view::npos ? content.size() : line_end;
        std::string_view line = content.substr(start, segment_end - start);

        const std::size_t message_pos = line.find("8=");
        if (message_pos != std::string_view::npos) {
            messages.emplace_back(line.substr(message_pos));
        }

        start = segment_end + 1;
    }

    if (messages.empty()) {
        const std::size_t message_pos = content.find("8=");
        if (message_pos != std::string_view::npos) {
            messages.emplace_back(std::string(content.substr(message_pos)));
        }
    }

    return messages;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> messages;

    if (argc > 1) {
        try {
            const std::string file_content = readFile(argv[1]);
            messages = extractMessages(file_content);
        } catch (const std::exception& ex) {
            std::cerr << "Error: " << ex.what() << '\n';
            return 1;
        }
    } else {
        const std::string message =
            "8=FIX.4.4\x01"
            "9=70\x01"
            "35=A\x01"
            "49=CLIENT\x01"
            "56=EXECUTOR\x01"
            "34=1\x01"
            "52=20260717-12:00:00.000\x01"
            "98=0\x01"
            "108=30\x01"
            "10=023\x01";
        messages.push_back(message);
    }

    if (messages.empty()) {
        std::cout << "No FIX messages found.\n";
        return 0;
    }

    std::cout << "Parsed " << messages.size() << " FIX message(s).\n";
    for (std::size_t index = 0; index < messages.size(); ++index) {
        std::cout << "\nMessage " << (index + 1) << ":\n";
        FixMessageParser parser(messages[index]);
        const auto result = parser.parse();

        for (const auto& field : result.fields) {
            std::cout << field.tag << "=" << field.value << '\n';
        }

        std::cout << "Message Type (35): "
                  << parser.findValue(result.fields, 35).value_or(std::string_view{"<missing>"})
                  << '\n';
        std::cout << "Body Length (9): "
                  << (result.body_length ? std::to_string(*result.body_length) : std::string{"<missing>"})
                  << '\n';
        std::cout << "Checksum (10): "
                  << (result.checksum ? std::to_string(*result.checksum) : std::string{"<missing>"})
                  << '\n';
        std::cout << "Checksum valid: " << (result.checksum_valid ? "true" : "false") << '\n';
    }

    return 0;
}

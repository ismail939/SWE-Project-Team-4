#include "utils/CsvUtils.h"
#include <iterator>
#include <utility>

namespace CsvUtils {

std::string escapeField(const std::string& field) {
    bool needsQuotes = false;
    for (char ch : field) {
        if (ch == ',' || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return field;
    }

    std::string escaped;
    escaped.reserve(field.size() + 2);
    escaped.push_back('"');
    for (char ch : field) {
        if (ch == '"') {
            escaped.push_back('"');
            escaped.push_back('"');
        } else {
            escaped.push_back(ch);
        }
    }
    escaped.push_back('"');
    return escaped;
}

std::string formatRow(const std::vector<std::string>& fields) {
    std::string row;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) {
            row.push_back(',');
        }
        row += escapeField(fields[i]);
    }
    return row;
}

std::vector<std::vector<std::string>> parseRecords(std::istream& in) {
    std::vector<std::vector<std::string>> records;
    if (!in) {
        return records;
    }

    std::string content(
        (std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>()
    );
    if (content.empty()) {
        return records;
    }

    // Strip UTF-8 BOM if present.
    std::size_t startIdx = 0;
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        startIdx = 3;
    }

    enum class State {
        FieldStart,
        InUnquoted,
        InQuotes,
        AfterClosingQuote
    };

    State state = State::FieldStart;
    std::vector<std::string> currentRow;
    std::string currentField;
    bool inRow = false;

    auto finishRow = [&]() {
        currentRow.push_back(std::move(currentField));
        currentField.clear();
        records.push_back(std::move(currentRow));
        currentRow.clear();
        inRow = false;
        state = State::FieldStart;
    };

    for (std::size_t i = startIdx; i < content.size(); ++i) {
        char ch = content[i];

        switch (state) {
            case State::FieldStart:
                if (ch == '"') {
                    inRow = true;
                    state = State::InQuotes;
                } else if (ch == ',') {
                    inRow = true;
                    currentRow.push_back(std::move(currentField));
                    currentField.clear();
                } else if (ch == '\r') {
                    if (i + 1 < content.size() && content[i + 1] == '\n') {
                        ++i;
                    }
                    if (inRow) {
                        finishRow();
                    }
                } else if (ch == '\n') {
                    if (inRow) {
                        finishRow();
                    }
                } else {
                    inRow = true;
                    currentField.push_back(ch);
                    state = State::InUnquoted;
                }
                break;

            case State::InUnquoted:
                if (ch == ',') {
                    currentRow.push_back(std::move(currentField));
                    currentField.clear();
                    state = State::FieldStart;
                } else if (ch == '\r') {
                    if (i + 1 < content.size() && content[i + 1] == '\n') {
                        ++i;
                    }
                    finishRow();
                } else if (ch == '\n') {
                    finishRow();
                } else {
                    currentField.push_back(ch);
                }
                break;

            case State::InQuotes:
                if (ch == '"') {
                    if (i + 1 < content.size() && content[i + 1] == '"') {
                        currentField.push_back('"');
                        ++i;
                    } else {
                        state = State::AfterClosingQuote;
                    }
                } else {
                    currentField.push_back(ch);
                }
                break;

            case State::AfterClosingQuote:
                if (ch == ',') {
                    currentRow.push_back(std::move(currentField));
                    currentField.clear();
                    state = State::FieldStart;
                } else if (ch == '\r') {
                    if (i + 1 < content.size() && content[i + 1] == '\n') {
                        ++i;
                    }
                    finishRow();
                } else if (ch == '\n') {
                    finishRow();
                } else {
                    // Leniently preserve any unexpected trailing characters after a closing quote.
                    currentField.push_back(ch);
                }
                break;
        }
    }

    // Safely discard an unclosed-quote malformed tail; otherwise finalize the last row.
    if (inRow && state != State::InQuotes) {
        finishRow();
    }

    return records;
}

} // namespace CsvUtils

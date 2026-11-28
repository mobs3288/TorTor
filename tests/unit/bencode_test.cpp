#include "support/test_framework.hpp"

#include "bencode/decode.hpp"
#include "bencode/encode.hpp"

#include <limits>
#include <string>
#include <string_view>

namespace {

using tortor::common::ByteSpan;
using tortor::common::Limits;
using tortor::common::ParseError;
using tortor::bencode::Value;

ByteSpan span(std::string_view text) {
    return tortor::common::asBytes(text);
}

ParseError::Code errorCode(const tortor::common::Result<Value, ParseError>& result) {
    return result.error().code;
}

} // namespace

TEST(Bencode, Integers) {
    const Limits limits;
    auto positive = tortor::bencode::decode(span("i42e"), limits);
    EXPECT_TRUE(positive.ok());
    if (positive.ok()) {
        EXPECT_EQ(positive.value().kind, Value::Kind::Integer);
        EXPECT_EQ(positive.value().integer, 42);
    }

    auto negative = tortor::bencode::decode(span("i-9223372036854775808e"), limits);
    EXPECT_TRUE(negative.ok());
    if (negative.ok()) {
        EXPECT_EQ(negative.value().integer, std::numeric_limits<std::int64_t>::min());
    }
}

TEST(Bencode, StringsListsAndDicts) {
    const Limits limits;
    auto string = tortor::bencode::decode(span("4:spam"), limits);
    EXPECT_TRUE(string.ok());
    if (string.ok()) {
        EXPECT_EQ(string.value().str, std::string("spam"));
    }

    auto list = tortor::bencode::decode(span("l4:spami42ee"), limits);
    EXPECT_TRUE(list.ok());
    if (list.ok()) {
        EXPECT_EQ(list.value().list.size(), std::size_t{2});
        EXPECT_EQ(list.value().list[1].integer, 42);
    }

    auto dict = tortor::bencode::decode(span("d3:cow3:moo4:spam4:eggse"), limits);
    EXPECT_TRUE(dict.ok());
    if (dict.ok()) {
        const Value* cow = dict.value().find("cow");
        EXPECT_TRUE(cow != nullptr);
        if (cow != nullptr) {
            EXPECT_EQ(cow->str, std::string("moo"));
        }
    }
}

TEST(Bencode, RejectsMalformedIntegers) {
    const Limits limits;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("i03e"), limits)),
              ParseError::Code::BadValue);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("i-0e"), limits)),
              ParseError::Code::BadValue);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("ie"), limits)),
              ParseError::Code::BadValue);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("i9223372036854775808e"), limits)),
              ParseError::Code::Overflow);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("i42"), limits)),
              ParseError::Code::Truncated);
}

TEST(Bencode, RejectsTrailingBytesAndBadStrings) {
    const Limits limits;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("i1ex"), limits)),
              ParseError::Code::BadValue);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("3:ab"), limits)),
              ParseError::Code::Truncated);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("01:a"), limits)),
              ParseError::Code::BadValue);

    Limits small;
    small.maxStrLen = 2;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("3:abc"), small)),
              ParseError::Code::TooLarge);
}

TEST(Bencode, RejectsUnsortedAndDuplicateKeys) {
    const Limits limits;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("d1:b1:x1:a1:ye"), limits)),
              ParseError::Code::BadValue);
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("d1:a1:x1:a1:ye"), limits)),
              ParseError::Code::DuplicateKey);
}

TEST(Bencode, EnforcesDepthAndItemCaps) {
    Limits limits;
    limits.maxDepth = 4;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("lllll1:aeeeee"), limits)),
              ParseError::Code::BadDepth);

    Limits itemLimits;
    itemLimits.maxItems = 2;
    EXPECT_EQ(errorCode(tortor::bencode::decode(span("l1:a1:b1:ce"), itemLimits)),
              ParseError::Code::TooLarge);
}

TEST(Bencode, EncodeIsCanonical) {
    Value dict = Value::makeDict();
    dict.dict.emplace_back("b", Value::makeInteger(2));
    dict.dict.emplace_back("a", Value::makeInteger(1));
    EXPECT_EQ(tortor::bencode::encode(dict), std::string("d1:ai1e1:bi2ee"));
}

TEST(Bencode, FindsRawInfoBytes) {
    const std::string bytes = "d4:infod3:foo2:bae5:otheri1ee";
    const Limits limits;
    auto raw = tortor::bencode::findTopLevelDictValue(span(bytes), "info", limits);
    EXPECT_TRUE(raw.ok());
    if (raw.ok() && raw.value().has_value()) {
        const ByteSpan value = *raw.value();
        EXPECT_EQ(std::string(reinterpret_cast<const char*>(value.data()), value.size()),
                  std::string("d3:foo2:bae"));
    }

    auto missing = tortor::bencode::findTopLevelDictValue(span(bytes), "nope", limits);
    EXPECT_TRUE(missing.ok());
    if (missing.ok()) {
        EXPECT_FALSE(missing.value().has_value());
    }

    EXPECT_EQ(tortor::bencode::findTopLevelDictValue(span("i1e"), "info", limits).error().code,
              ParseError::Code::BadType);
}

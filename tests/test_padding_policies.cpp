// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

struct Outcome {
    bool ok;
    base64_avx2::ErrorCode code;
    std::size_t index;
    std::string output;
};

struct PolicyRow {
    std::string input;
    Outcome required;
    Outcome optional;
    Outcome omitted;
};

std::string zeros(std::size_t count) { return std::string(count, '\0'); }

Outcome ok_out(std::string output) {
    return Outcome{true, base64_avx2::ErrorCode::Ok, base64_avx2::npos, std::move(output)};
}

Outcome err_out(base64_avx2::ErrorCode code, std::size_t index) {
    return Outcome{false, code, index, std::string()};
}

// Structural expectations written directly from the documented padding table.
// Every listed valid outcome is canonical as well, so the same table applies
// with canonical == true and canonical == false.
std::vector<PolicyRow> policy_rows() {
    return {
        {"", ok_out(""), ok_out(""), ok_out("")},
        {"A", err_out(InvalidLength, 1), err_out(InvalidLength, 1), err_out(InvalidLength, 1)},
        {"AA", err_out(InvalidLength, 2), ok_out(zeros(1)), ok_out(zeros(1))},
        {"AAA", err_out(InvalidLength, 3), ok_out(zeros(2)), ok_out(zeros(2))},
        {"AAAA", ok_out(zeros(3)), ok_out(zeros(3)), ok_out(zeros(3))},
        {"AAAAA", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"AAAAAA", err_out(InvalidLength, 6), ok_out(zeros(4)), ok_out(zeros(4))},
        {"AAAAAAA", err_out(InvalidLength, 7), ok_out(zeros(5)), ok_out(zeros(5))},
        {"AAAAAAAA", ok_out(zeros(6)), ok_out(zeros(6)), ok_out(zeros(6))},
        {"Zg", err_out(InvalidLength, 2), ok_out("f"), ok_out("f")},
        {"Zg=", err_out(InvalidLength, 3), err_out(InvalidLength, 3), err_out(InvalidPadding, 2)},
        {"Zg==", ok_out("f"), ok_out("f"), err_out(InvalidPadding, 2)},
        {"Zg===", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"Zg====", err_out(InvalidLength, 6), err_out(InvalidLength, 6), err_out(InvalidPadding, 2)},
        {"Zg=====", err_out(InvalidLength, 7), err_out(InvalidLength, 7), err_out(InvalidPadding, 2)},
        {"Zg======", err_out(InvalidPadding, 2), err_out(InvalidPadding, 2), err_out(InvalidPadding, 2)},
        {"Zm8", err_out(InvalidLength, 3), ok_out("fo"), ok_out("fo")},
        {"Zm8=", ok_out("fo"), ok_out("fo"), err_out(InvalidPadding, 3)},
        {"Zm8==", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"Zm8===", err_out(InvalidLength, 6), err_out(InvalidLength, 6), err_out(InvalidPadding, 3)},
        {"=", err_out(InvalidLength, 1), err_out(InvalidLength, 1), err_out(InvalidLength, 1)},
        {"==", err_out(InvalidLength, 2), err_out(InvalidLength, 2), err_out(InvalidPadding, 0)},
        {"===", err_out(InvalidLength, 3), err_out(InvalidLength, 3), err_out(InvalidPadding, 0)},
        {"====", err_out(InvalidPadding, 0), err_out(InvalidPadding, 0), err_out(InvalidPadding, 0)},
        {"=====", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"A=", err_out(InvalidLength, 2), err_out(InvalidLength, 2), err_out(InvalidPadding, 1)},
        {"A==", err_out(InvalidLength, 3), err_out(InvalidLength, 3), err_out(InvalidPadding, 1)},
        {"A===", err_out(InvalidPadding, 1), err_out(InvalidPadding, 1), err_out(InvalidPadding, 1)},
        {"AA=", err_out(InvalidLength, 3), err_out(InvalidLength, 3), err_out(InvalidPadding, 2)},
        {"AA==", ok_out(zeros(1)), ok_out(zeros(1)), err_out(InvalidPadding, 2)},
        {"AA===", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"AAA=", ok_out(zeros(2)), ok_out(zeros(2)), err_out(InvalidPadding, 3)},
        {"AAA==", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"AAAA=", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"AAAA==", err_out(InvalidLength, 6), err_out(InvalidLength, 6), err_out(InvalidPadding, 4)},
        {"AAAA===", err_out(InvalidLength, 7), err_out(InvalidLength, 7), err_out(InvalidPadding, 4)},
        {"AAAA====", err_out(InvalidPadding, 4), err_out(InvalidPadding, 4), err_out(InvalidPadding, 4)},
        {"AAAAA===", err_out(InvalidPadding, 5), err_out(InvalidPadding, 5), err_out(InvalidPadding, 5)},
        {"=AAA", err_out(InvalidPadding, 0), err_out(InvalidPadding, 0), err_out(InvalidPadding, 0)},
        {"A=AA", err_out(InvalidPadding, 1), err_out(InvalidPadding, 1), err_out(InvalidPadding, 1)},
        {"AA=A", err_out(InvalidPadding, 2), err_out(InvalidPadding, 2), err_out(InvalidPadding, 2)},
        {"AA==A", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"A=AA$AAA", err_out(InvalidPadding, 1), err_out(InvalidPadding, 1), err_out(InvalidPadding, 1)},
        {"AAAA$AAA", err_out(InvalidCharacter, 4), err_out(InvalidCharacter, 4), err_out(InvalidCharacter, 4)},
        {"$$$", err_out(InvalidLength, 3), err_out(InvalidCharacter, 0), err_out(InvalidCharacter, 0)},
        {"$$$=", err_out(InvalidCharacter, 0), err_out(InvalidCharacter, 0), err_out(InvalidCharacter, 0)},
        {"Zg=$", err_out(InvalidPadding, 2), err_out(InvalidPadding, 2), err_out(InvalidPadding, 2)},
        {"Zg==$", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"AAAA=AAA", err_out(InvalidPadding, 4), err_out(InvalidPadding, 4), err_out(InvalidPadding, 4)},
        {"AAAAA=AA", err_out(InvalidPadding, 5), err_out(InvalidPadding, 5), err_out(InvalidPadding, 5)},
        {"AAAAAAA=", ok_out(zeros(5)), ok_out(zeros(5)), err_out(InvalidPadding, 7)},
        {"AAAAAA==", ok_out(zeros(4)), ok_out(zeros(4)), err_out(InvalidPadding, 6)},
        {"AAAAZg==", ok_out(zeros(3) + "f"), ok_out(zeros(3) + "f"), err_out(InvalidPadding, 6)},
        {"AAAAZg", err_out(InvalidLength, 6), ok_out(zeros(3) + "f"), ok_out(zeros(3) + "f")},
        {"AAAAZg=", err_out(InvalidLength, 7), err_out(InvalidLength, 7), err_out(InvalidPadding, 6)},
        {"AAAAZg===", err_out(InvalidLength, 9), err_out(InvalidLength, 9), err_out(InvalidLength, 9)},
        {"AA=A====", err_out(InvalidPadding, 4), err_out(InvalidPadding, 4), err_out(InvalidPadding, 2)},
        // Additional precedence rows: structural padding-run errors beat earlier
        // invalid characters, while Omitted reports the first bad payload byte.
        {"A$==", err_out(InvalidCharacter, 1), err_out(InvalidCharacter, 1), err_out(InvalidCharacter, 1)},
        {"A$=", err_out(InvalidLength, 3), err_out(InvalidLength, 3), err_out(InvalidCharacter, 1)},
        {"AB$==", err_out(InvalidLength, 5), err_out(InvalidLength, 5), err_out(InvalidLength, 5)},
        {"A$AA====", err_out(InvalidPadding, 4), err_out(InvalidPadding, 4), err_out(InvalidCharacter, 1)},
        {"A$AAA===", err_out(InvalidPadding, 5), err_out(InvalidPadding, 5), err_out(InvalidCharacter, 1)},
        {"AB=A====", err_out(InvalidPadding, 4), err_out(InvalidPadding, 4), err_out(InvalidPadding, 2)},
        {"=A==", err_out(InvalidPadding, 0), err_out(InvalidPadding, 0), err_out(InvalidPadding, 0)},
        {"A==A", err_out(InvalidPadding, 1), err_out(InvalidPadding, 1), err_out(InvalidPadding, 1)},
        {"AAA===", err_out(InvalidLength, 6), err_out(InvalidLength, 6), err_out(InvalidPadding, 3)},
    };
}

} // namespace

TEST(PaddingPolicies, StructuralMatrixBothAlphabetsBothCanonicalModes) {
    for (const PolicyRow& row : policy_rows()) {
        for (const bool expected_canonical : {true, false}) {
            const Outcome* outcomes[3] = {&row.required, &row.optional, &row.omitted};
            const base64_avx2::DecodePadding paddings[3] = {Required, Optional, Omitted};
            for (std::size_t policy = 0; policy < 3; ++policy) {
                const Outcome& expected = *outcomes[policy];
                for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                    if (expected.ok) {
                        EXPECT_VALID_EXPLICIT_CTX(row.input, alphabet, paddings[policy],
                                                  expected_canonical, expected.output, "policy matrix");
                    } else {
                        EXPECT_ERROR_EXPLICIT_CTX(row.input, alphabet, paddings[policy],
                                                  expected_canonical, expected.code, expected.index,
                                                  "policy matrix");
                    }
                }
            }
        }
    }
}

TEST(PaddingPolicies, StructuralMatrixMatchesReferenceForAllVariations) {
    for (const PolicyRow& row : policy_rows()) {
        CHECK_DECODE_ALL(row.input);
    }
}

TEST(PaddingPolicies, DocumentationExamples) {
    // "Zg==", "Zm8=", "Zm9v" are valid in every policy except Omitted for the
    // padded examples.
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        EXPECT_VALID_EXPLICIT("Zg==", alphabet, Required, true, "f");
        EXPECT_VALID_EXPLICIT("Zg==", alphabet, Optional, true, "f");
        EXPECT_ERROR_EXPLICIT("Zg==", alphabet, Omitted, true, InvalidPadding, 2);
        EXPECT_VALID_EXPLICIT("Zm8=", alphabet, Required, true, "fo");
        EXPECT_VALID_EXPLICIT("Zm8=", alphabet, Optional, true, "fo");
        EXPECT_ERROR_EXPLICIT("Zm8=", alphabet, Omitted, true, InvalidPadding, 3);
        EXPECT_VALID_EXPLICIT("Zm9v", alphabet, Required, true, "foo");
        EXPECT_VALID_EXPLICIT("Zm9v", alphabet, Optional, true, "foo");
        EXPECT_VALID_EXPLICIT("Zm9v", alphabet, Omitted, true, "foo");
    }

    // "Zg" and "Zm8" are valid only with Optional or Omitted.
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        EXPECT_ERROR_EXPLICIT("Zg", alphabet, Required, true, InvalidLength, 2);
        EXPECT_VALID_EXPLICIT("Zg", alphabet, Optional, true, "f");
        EXPECT_VALID_EXPLICIT("Zg", alphabet, Omitted, true, "f");
        EXPECT_ERROR_EXPLICIT("Zm8", alphabet, Required, true, InvalidLength, 3);
        EXPECT_VALID_EXPLICIT("Zm8", alphabet, Optional, true, "fo");
        EXPECT_VALID_EXPLICIT("Zm8", alphabet, Omitted, true, "fo");
    }

    // "Zg=" is never valid.
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        EXPECT_ERROR_EXPLICIT("Zg=", alphabet, Required, true, InvalidLength, 3);
        EXPECT_ERROR_EXPLICIT("Zg=", alphabet, Optional, true, InvalidLength, 3);
        EXPECT_ERROR_EXPLICIT("Zg=", alphabet, Omitted, true, InvalidPadding, 2);
        EXPECT_ERROR_EXPLICIT("Zg=", alphabet, Optional, false, InvalidLength, 3);
        EXPECT_ERROR_EXPLICIT("Zg=", alphabet, Omitted, false, InvalidPadding, 2);
    }

    // Length errors precede character errors, and character errors precede padding
    // errors at the same structural state.
    EXPECT_ERROR_EXPLICIT("$$$", Standard, Required, true, InvalidLength, 3);
    EXPECT_ERROR_EXPLICIT("$$$=", Standard, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("Zg=", Standard, Required, true, InvalidLength, 3);
    EXPECT_ERROR_EXPLICIT("Zg=$", Standard, Required, true, InvalidPadding, 2);
    // The length check comes first in the Required/Optional padded branches.
    EXPECT_ERROR_EXPLICIT("=====", Standard, Required, true, InvalidLength, 5);
    EXPECT_ERROR_EXPLICIT("=====", Standard, Optional, true, InvalidLength, 5);
    EXPECT_ERROR_EXPLICIT("=====", Standard, Omitted, true, InvalidLength, 5);
}

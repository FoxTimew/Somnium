// Checks standard digest vectors and padding boundaries against independently known values.
// Publication integrity must be identical across all runner architectures.
#include <array>
#include <doctest/doctest.h>
#include <ostream>
#include <somnium/core/sha256.hpp>
#include <string_view>
TEST_CASE("SHA-256 standard vectors") {
    const auto hash = [](std::string_view text) {
        return somnium::core::sha256(std::as_bytes(std::span(text.data(), text.size())));
    };
    CHECK(hash("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hash("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(hash(std::string(1000000, 'a')) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("SHA-256 binary blocks and padding boundaries") {
    // Independent digests from Python hashlib, including all byte values and a partial block.
    constexpr std::array<std::size_t, 9> sizes{55, 56, 63, 64, 65, 127, 128, 129, 4097};
    constexpr std::array<std::string_view, 9> expected{
        "463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59",
        "da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562",
        "29af2686fd53374a36b0846694cc342177e428d1647515f078784d69cdb9e488",
        "fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108",
        "4bfd2c8b6f1eec7a2afeb48b934ee4b2694182027e6d0fc075074f2fabb31781",
        "92ca0fa6651ee2f97b884b7246a562fa71250fedefe5ebf270d31c546bfea976",
        "471fb943aa23c511f6f72f8d1652d9c880cfa392ad80503120547703e56a2be5",
        "5099c6a56203f9687f7d33f4bfdf576d31dc91f6b695ecea38b2770c87631135",
        "1e973d029df2b2c66cb42a942c5edb45966f02abaff29fe99410e44d271d0efc"};
    std::array<std::byte, 4097> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::byte>(i % 256);
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        CAPTURE(sizes[i]);
        CHECK(somnium::core::sha256(std::span(bytes).first(sizes[i])) == expected[i]);
    }
}

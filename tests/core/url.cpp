#include <minihttp/core/url.hpp>
#include <gtest/gtest.h>

using minihttp::Url;

TEST(UrlTest, ParseAbsoluteUrl) {
    Url url("https://example.com:443/a/b?q=1");

    EXPECT_TRUE(url.isValid());
    EXPECT_FALSE(url.isRelative());
    EXPECT_EQ(url.scheme(), "https");
    EXPECT_EQ(url.host(), "example.com");
    ASSERT_TRUE(url.port());
    EXPECT_EQ(*url.port(), 443);
    EXPECT_EQ(url.path(), "/a/b");
    EXPECT_TRUE(url.hasQuery());
    EXPECT_EQ(url.query(), "q=1");
    EXPECT_EQ(url.toString(), "https://example.com:443/a/b?q=1");
}

TEST(UrlTest, ParseAbsoluteUrlWithoutPath) {
    Url url("http://example.com");

    EXPECT_TRUE(url.isValid());
    EXPECT_EQ(url.scheme(), "http");
    EXPECT_EQ(url.host(), "example.com");
    EXPECT_EQ(url.path(), "/");
    EXPECT_EQ(url.requestTarget(), "/");
    EXPECT_EQ(url.toString(), "http://example.com");
}

TEST(UrlTest, ParseQueryWithoutPath) {
    Url url("https://example.com?x=1");

    EXPECT_TRUE(url.isValid());
    EXPECT_EQ(url.host(), "example.com");
    EXPECT_EQ(url.path(), "/");
    EXPECT_TRUE(url.hasQuery());
    EXPECT_EQ(url.query(), "x=1");
    EXPECT_EQ(url.requestTarget(), "/?x=1");
    EXPECT_EQ(url.toString(), "https://example.com?x=1");
}

TEST(UrlTest, ParseRelativePath) {
    Url url("foo/bar");

    EXPECT_TRUE(url.isValid());
    EXPECT_TRUE(url.isRelative());
    EXPECT_FALSE(url.hasAuthority());
    EXPECT_EQ(url.host(), "");
    EXPECT_EQ(url.path(), "foo/bar");
    EXPECT_EQ(url.toString(), "foo/bar");
}

TEST(UrlTest, ParseAbsolutePathReference) {
    Url url("/foo/bar?x=1");

    EXPECT_TRUE(url.isValid());
    EXPECT_TRUE(url.isRelative());
    EXPECT_FALSE(url.hasAuthority());
    EXPECT_EQ(url.path(), "/foo/bar");
    EXPECT_TRUE(url.hasQuery());
    EXPECT_EQ(url.query(), "x=1");
    EXPECT_EQ(url.toString(), "/foo/bar?x=1");
}

TEST(UrlTest, ParseNetworkPathReference) {
    Url url("//example.com/a");

    EXPECT_TRUE(url.isValid());
    EXPECT_TRUE(url.isRelative());
    EXPECT_TRUE(url.hasAuthority());
    EXPECT_EQ(url.host(), "example.com");
    EXPECT_EQ(url.path(), "/a");
    EXPECT_EQ(url.toString(), "//example.com/a");
}

TEST(UrlTest, EffectivePort) {
    EXPECT_EQ(Url("http://example.com").effectivePort(), 80);
    EXPECT_EQ(Url("https://example.com").effectivePort(), 443);
    EXPECT_EQ(Url("https://example.com:8443").effectivePort(), 8443);
}

TEST(UrlTest, RequestTarget) {
    EXPECT_EQ(Url("https://example.com").requestTarget(), "/");
    EXPECT_EQ(Url("https://example.com/a/b").requestTarget(), "/a/b");
    EXPECT_EQ(Url("https://example.com/a/b?q=1").requestTarget(), "/a/b?q=1");
}

TEST(UrlTest, PercentEncoding) {
    EXPECT_EQ(Url::encodeComponent("a b"), "a%20b");
    EXPECT_EQ(Url::encodeComponent("\n"), "%0A");
    EXPECT_EQ(Url::encodeComponent("a/b?c"), "a%2Fb%3Fc");

    EXPECT_EQ(Url::decodeComponent("a%20b"), "a b");
    EXPECT_EQ(Url::decodeComponent("%0A"), "\n");
    EXPECT_EQ(Url::decodeComponent("a%2Fb%3Fc"), "a/b?c");
}

TEST(UrlTest, InvalidPercentEncoding) {
    EXPECT_FALSE(Url("https://example.com/a%GG").isValid());
    EXPECT_FALSE(Url("https://example.com/a%").isValid());
    EXPECT_FALSE(Url("https://example.com/a%2").isValid());

    EXPECT_EQ(Url::decodeComponent("%GG"), std::nullopt);
    EXPECT_EQ(Url::decodeComponent("%"), std::nullopt);
    EXPECT_EQ(Url::decodeComponent("%2"), std::nullopt);
}

TEST(UrlTest, InvalidPort) {
    EXPECT_FALSE(Url("https://example.com:abc/").isValid());
    EXPECT_FALSE(Url("https://example.com:65536/").isValid());
    EXPECT_FALSE(Url("https://example.com:/").isValid());
}

TEST(UrlTest, RejectUserInfo) {
    EXPECT_FALSE(Url("https://user:pass@example.com/").isValid());
}

TEST(UrlTest, ResolveSimpleRelativePath) {
    Url base("https://example.com/dir/page");
    Url rel("child");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "https://example.com/dir/child");
}

TEST(UrlTest, ResolveParentRelativePath) {
    Url base("https://example.com/dir/a/page");
    Url rel("../x?q=1");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "https://example.com/dir/x?q=1");
}

TEST(UrlTest, ResolveAbsolutePath) {
    Url base("https://example.com/dir/page");
    Url rel("/x/../y");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "https://example.com/y");
}

TEST(UrlTest, ResolveQueryOnlyReference) {
    Url base("https://example.com/dir/page?old=1");
    Url rel("?new=2");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "https://example.com/dir/page?new=2");
}

TEST(UrlTest, ResolveNetworkPathReference) {
    Url base("https://example.com/dir/page");
    Url rel("//other.com/x");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "https://other.com/x");
}

TEST(UrlTest, ResolveAbsoluteUrlReturnsInput) {
    Url base("https://example.com/dir/page");
    Url rel("http://other.com/x");
    auto out = base.resolved(rel);

    EXPECT_TRUE(out.isValid());
    EXPECT_EQ(out.toString(), "http://other.com/x");
}

TEST(UrlTest, SetterRefreshesValidity) {
    Url url("https://example.com/a");
    EXPECT_TRUE(url.isValid());

    url.setPath("/bad path");
    EXPECT_FALSE(url.isValid());

    url.setPath("/good%20path");
    EXPECT_TRUE(url.isValid());
}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
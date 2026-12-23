#include "TestFramework.h"

#include "PluEngine/PluTypes.h"
#include "PluSTL/Path/Path.h"

#include <string>

using namespace Plu;

PLU_TEST(JsonStrings_StringRoundTrip)
{
    JSON json;
    json["name"] = String("Zażółć");
    PLU_CHECK(json["name"].is_string());
    PLU_CHECK(json["name"].get<std::string>() == "Zażółć");
    PLU_CHECK(json["name"].get<String>() == String("Zażółć"));
}

PLU_TEST(JsonStrings_WideStringIsStoredAsUtf8)
{
    const StringW wide(L"Zażółć gęślą jaźń \U0001F600");
    const JSON json = wide;
    PLU_CHECK(json.is_string());
    PLU_CHECK(json.get<std::string>() == "Zażółć gęślą jaźń \U0001F600");
    PLU_CHECK(json.get<StringW>() == wide);
}

PLU_TEST(JsonStrings_PathRoundTrip)
{
    const Path path("Assets/Meshes/Cube.pluasset");
    const PathW wide(L"Assets/Tekstury/Żółw.png");
    const JSON json = {{"path", path}, {"wide", wide}};
    PLU_CHECK(json["path"].is_string());
    PLU_CHECK(json["path"].get<Path>() == path);
    PLU_CHECK(json["wide"].is_string());
    PLU_CHECK(json["wide"].get<PathW>() == wide);
}

PLU_TEST(JsonStrings_EmptyAndDefaultValues)
{
    PLU_CHECK(JSON(String()).get<std::string>().empty());
    PLU_CHECK(JSON("").get<PathW>() == PathW());

    const JSON json = JSON::parse(R"({"name": "Cube"})");
    PLU_CHECK(json.value("name", String("fallback")) == String("Cube"));
    PLU_CHECK(json.value("missing", String("fallback")) == String("fallback"));
}

PLU_TEST(JsonStrings_WrongTypeThrows)
{
    bool threw = false;
    try { (void)JSON(5).get<String>(); }
    catch (const JSON::type_error&) { threw = true; }
    PLU_CHECK(threw);
}

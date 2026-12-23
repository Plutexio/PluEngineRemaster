//
// Created by Plutex on 23.12.2026.
//

#ifndef PLUENGINE_JSONSTRINGS_H
#define PLUENGINE_JSONSTRINGS_H

#include <string>
#include <type_traits>

#include <nlohmann/json.hpp>

#include "PluSTL/Path/Path.h"
#include "PluSTL/String/String.h"

namespace nlohmann
{
    template <typename CharT, typename Allocator>
    struct adl_serializer<Plu::BasicString<CharT, Allocator>>
    {
        using StringType = Plu::BasicString<CharT, Allocator>;

        template <typename BasicJsonType>
        static void to_json(BasicJsonType& json, const StringType& value)
        {
            if constexpr (std::is_same_v<CharT, char>)
            {
                json = std::string(value.CStr(), value.Length());
            }
            else
            {
                const Plu::String utf8 = value.ToNarrow();
                json = std::string(utf8.CStr(), utf8.Length());
            }
        }

        template <typename BasicJsonType>
        static void from_json(const BasicJsonType& json, StringType& value)
        {
            const std::string& utf8 = json.template get_ref<const std::string&>();
            if constexpr (std::is_same_v<CharT, char>)
            {
                value = StringType(utf8.data(), utf8.size());
            }
            else
            {
                value = StringType::FromNarrow(utf8.c_str());
            }
        }
    };

    template <typename CharT, typename Allocator>
    struct adl_serializer<Plu::BasicPath<CharT, Allocator>>
    {
        using PathType = Plu::BasicPath<CharT, Allocator>;
        using StringType = typename PathType::StringType;

        template <typename BasicJsonType>
        static void to_json(BasicJsonType& json, const PathType& value)
        {
            json = value.ToString();
        }

        template <typename BasicJsonType>
        static void from_json(const BasicJsonType& json, PathType& value)
        {
            value = PathType(json.template get<StringType>());
        }
    };
}

#endif //PLUENGINE_JSONSTRINGS_H

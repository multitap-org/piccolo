#pragma once

// A question piccolo asks by itself (SAFE START, SHADER TOO SLOW, the settings
// that couldn't be read, the text a core wants), for the page's sidebar: the
// "live" document carries the one that is up and the page answers it. No GUI
// here.

#include <cstdint>
#include <string>
#include <vector>

#include "web_document.h"

struct WebQuestion
{
    std::string id;                    // "": none is up
    std::string title;
    std::vector<std::string> text;     // its paragraphs
    std::vector<std::string> buttons;  // the answers, by their number
    int32_t     closed = 0;            // the answer of closing it
    bool        input = false;         // it wants a text, sent with the answer
    bool        digits = false;
    uint32_t    max_length = 0;        // 0: no limit
    std::string initial;
};

struct WebAnswer
{
    std::string id;       // "": none came
    int32_t     button = 0;
    std::string text;
};

void web_question_write(WebDocument* document, const WebQuestion* question);
// The page's command "question:<id>". False: it is about something else.
bool web_question_run(const WebQuestion* question, const char* key, int32_t button, const char* text, WebAnswer* answer);

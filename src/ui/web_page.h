#pragma once

// The sidebar's pages that aren't settings (RECENT, the paired devices, the
// hotkeys...), as plain data: what a page holds is filled once, and the two
// documents of web_shell.h are written from it. The format: piccolo-agents
// docs/web-shell.md. No GUI here.

#include <cstdint>
#include <string>
#include <vector>

#include "web_document.h"

struct WebPageOption
{
    std::string value;
    std::string label;
};

// A small button of a row. The page sends back `key`, `a` and `text`.
struct WebPageButton
{
    std::string key;
    std::string label;
    std::string help;
    std::string text;
    std::string confirm;      // asked first ("": not)
    int32_t     a = 0;
    bool        enabled = true;
    bool        canvas = false;   // the keys go to piccolo after it (a control is about to be pressed)
};

enum class WebRowType
{
    info,      // a line that is only read
    action,    // a button: `a` and `argument` come back with it
    boolean,
    choice,
    integer,   // min to max: a slider
    text,
    folder,    // a folder of the page's filesystem, chosen there
    copy,      // a text to copy, with its QR
};

struct WebPageRow
{
    std::string key;          // no two rows alike, in all the pages
    WebRowType  type = WebRowType::info;
    std::string label;
    std::string help;
    std::string value;
    std::string shown;        // in place of `value` ("": the value itself)
    std::string note;         // a line under it
    std::string confirm;
    std::string argument;
    std::string copied;       // copy: what its button says for a moment
    std::string qr;
    int32_t     a = 0;
    int32_t     min = 0;
    int32_t     max = 0;      // text: the most letters
    bool        enabled = true;
    bool        can_reset = false;
    bool        native = false;   // action: what it opens is drawn in the picture
    bool        canvas = false;   // action: the keys go to piccolo after it
    bool        adds = false;     // folder: a button that adds one, no value yet
    std::vector<WebPageOption> options;
    std::vector<WebPageButton> buttons;
};

struct WebPageSection
{
    std::string id;
    std::string label;
    std::string note;
    std::vector<WebPageRow> rows;
};

struct WebPage
{
    std::string id;
    std::string label;
    std::string note;
    std::string parent;       // the page its way in is on ("": the list)
    bool        tab = false;  // beside FILES and SETTINGS, not in the list
    std::vector<WebPageSection> sections;
};

// The last one added (they are filled in order).
WebPage* web_page_add(std::vector<WebPage>* pages, const char* id, const char* label);
WebPageSection* web_page_section(WebPage* page, const char* id, const char* label);
WebPageRow* web_page_row(WebPageSection* section, WebRowType type, const char* key, const char* label, const char* help);
WebPageButton* web_page_button(WebPageRow* row, const char* key, const char* label, const char* help);

void web_page_write_schema(WebDocument* document, const WebPage* page);
void web_page_write_values(WebDocument* document, const WebPage* page);

// The row of `key` as it is shown now; nullptr: it is
// not there any more, or it is greyed out.
const WebPageRow* web_page_find_row(const std::vector<WebPage>* pages, const char* key);
bool web_page_offers(const WebPageRow* row, const char* value);

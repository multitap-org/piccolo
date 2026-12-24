#include "web_page.h"

WebPage* web_page_add(std::vector<WebPage>* pages, const char* id, const char* label)
{
    WebPage page;
    page.id = id;
    page.label = label;
    pages->push_back(page);
    return &pages->back();
}

WebPageSection* web_page_section(WebPage* page, const char* id, const char* label)
{
    WebPageSection section;
    section.id = id;
    section.label = label;
    page->sections.push_back(section);
    return &page->sections.back();
}

WebPageRow* web_page_row(WebPageSection* section, WebRowType type, const char* key, const char* label, const char* help)
{
    WebPageRow row;
    row.type = type;
    row.key = key;
    row.label = label;
    row.help = help;
    section->rows.push_back(row);
    return &section->rows.back();
}

WebPageButton* web_page_button(WebPageRow* row, const char* key, const char* label, const char* help)
{
    WebPageButton button;
    button.key = key;
    button.label = label;
    button.help = help;
    row->buttons.push_back(button);
    return &row->buttons.back();
}

// --- The documents ------------------------------------------------------------

static const char* type_name(WebRowType type)
{
    switch (type)
    {
    case WebRowType::info:    return "info";
    case WebRowType::action:  return "action";
    case WebRowType::boolean: return "bool";
    case WebRowType::choice:  return "enum";
    case WebRowType::integer: return "int";
    case WebRowType::text:    return "text";
    case WebRowType::folder:  return "folder";
    case WebRowType::copy:    return "copy";
    }
    return "info";
}

static void write_if(WebDocument* document, const char* key, const char* text)
{
    if (text[0] != '\0')
    {
        web_document_string(document, key, text);
    }
}

static void write_buttons(WebDocument* document, const WebPageRow* row)
{
    if (row->buttons.empty())
    {
        return;
    }
    web_document_open(document, "buttons", '[');
    for (size_t i = 0; i < row->buttons.size(); i++)
    {
        const WebPageButton* button = &row->buttons[i];
        web_document_open(document, nullptr, '{');
        web_document_string(document, "key", button->key.c_str());
        web_document_int(document, "a", button->a);
        web_document_string(document, "text", button->text.c_str());
        web_document_string(document, "label", button->label.c_str());
        web_document_string(document, "help", button->help.c_str());
        write_if(document, "confirm", button->confirm.c_str());
        web_document_bool(document, "enabled", button->enabled);
        web_document_bool(document, "canvas", button->canvas);
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
}

static void write_row(WebDocument* document, const WebPageRow* row)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", row->key.c_str());
    web_document_string(document, "type", type_name(row->type));
    web_document_string(document, "label", row->label.c_str());
    web_document_string(document, "help", row->help.c_str());
    write_if(document, "confirm", row->confirm.c_str());
    if (row->type == WebRowType::action)
    {
        web_document_int(document, "a", row->a);
        web_document_string(document, "text", row->argument.c_str());
        web_document_bool(document, "native", row->native);
        web_document_bool(document, "canvas", row->canvas);
    }
    if (row->type == WebRowType::folder)
    {
        web_document_bool(document, "adds", row->adds);
    }
    if (row->type == WebRowType::integer)
    {
        web_document_int(document, "min", row->min);
        web_document_int(document, "max", row->max);
        web_document_int(document, "step", 1);
    }
    if (row->type == WebRowType::text)
    {
        web_document_int(document, "max_length", row->max);
    }
    if (row->type == WebRowType::choice)
    {
        web_document_open(document, "options", '[');
        for (size_t i = 0; i < row->options.size(); i++)
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "value", row->options[i].value.c_str());
            web_document_string(document, "label", row->options[i].label.c_str());
            web_document_close(document, '}');
        }
        web_document_close(document, ']');
    }
    write_buttons(document, row);
    web_document_close(document, '}');
}

void web_page_write_schema(WebDocument* document, const WebPage* page)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", page->id.c_str());
    web_document_string(document, "label", page->label.c_str());
    web_document_bool(document, "form", true);   // no SCOPE and no RESET ALL: there are no settings in it
    web_document_bool(document, "tab", page->tab);
    write_if(document, "parent", page->parent.c_str());
    write_if(document, "note", page->note.c_str());
    web_document_open(document, "sections", '[');
    for (size_t s = 0; s < page->sections.size(); s++)
    {
        const WebPageSection* section = &page->sections[s];
        web_document_open(document, nullptr, '{');
        web_document_string(document, "id", section->id.c_str());
        web_document_string(document, "label", section->label.c_str());
        write_if(document, "note", section->note.c_str());
        web_document_open(document, "rows", '[');
        for (size_t r = 0; r < section->rows.size(); r++)
        {
            write_row(document, &section->rows[r]);
        }
        web_document_close(document, ']');
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

void web_page_write_values(WebDocument* document, const WebPage* page)
{
    for (size_t s = 0; s < page->sections.size(); s++)
    {
        for (size_t r = 0; r < page->sections[s].rows.size(); r++)
        {
            const WebPageRow* row = &page->sections[s].rows[r];
            web_document_open(document, row->key.c_str(), '{');
            web_document_string(document, "value", row->value.c_str());
            write_if(document, "text", row->shown.c_str());
            write_if(document, "note", row->note.c_str());
            write_if(document, "qr", row->qr.c_str());
            web_document_bool(document, "enabled", row->enabled);
            web_document_bool(document, "can_reset", row->can_reset);
            web_document_close(document, '}');
        }
    }
}

// --- What a press was shown with ------------------------------------------------

const WebPageRow* web_page_find_row(const std::vector<WebPage>* pages, const char* key)
{
    for (size_t p = 0; p < pages->size(); p++)
    {
        for (size_t s = 0; s < (*pages)[p].sections.size(); s++)
        {
            const std::vector<WebPageRow>* rows = &(*pages)[p].sections[s].rows;
            for (size_t r = 0; r < rows->size(); r++)
            {
                if ((*rows)[r].key == key)
                {
                    return (*rows)[r].enabled ? &(*rows)[r] : nullptr;
                }
            }
        }
    }
    return nullptr;
}

bool web_page_offers(const WebPageRow* row, const char* value)
{
    for (size_t i = 0; i < row->options.size(); i++)
    {
        if (row->options[i].value == value)
        {
            return true;
        }
    }
    return false;
}

#include "web_question.h"

#include <cstring>

static const char* const QUESTION_KEY = "question:";

void web_question_write(WebDocument* document, const WebQuestion* question)
{
    web_document_open(document, "question", '{');
    web_document_string(document, "id", question->id.c_str());
    web_document_string(document, "title", question->title.c_str());
    web_document_open(document, "text", '[');
    for (size_t i = 0; i < question->text.size(); i++)
    {
        web_document_string(document, nullptr, question->text[i].c_str());
    }
    web_document_close(document, ']');
    web_document_open(document, "buttons", '[');
    for (size_t i = 0; i < question->buttons.size(); i++)
    {
        web_document_string(document, nullptr, question->buttons[i].c_str());
    }
    web_document_close(document, ']');
    web_document_int(document, "closed", question->closed);
    web_document_bool(document, "input", question->input);
    web_document_bool(document, "digits", question->digits);
    web_document_int(document, "max_length", static_cast<int32_t>(question->max_length));
    web_document_string(document, "initial", question->initial.c_str());
    web_document_close(document, '}');
}

bool web_question_run(const WebQuestion* question, const char* key, int32_t button, const char* text, WebAnswer* answer)
{
    size_t start = std::strlen(QUESTION_KEY);
    if (std::strncmp(key, QUESTION_KEY, start) != 0)
    {
        return false;
    }
    // The one that is up, not one that was answered or replaced meanwhile.
    if (!question->id.empty() && question->id == key + start && button >= 0 && static_cast<size_t>(button) < question->buttons.size())
    {
        answer->id = question->id;
        answer->button = button;
        answer->text = text;
    }
    return true;
}

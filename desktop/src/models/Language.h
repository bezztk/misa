#ifndef DESKTOP_LANGUAGE_H
#define DESKTOP_LANGUAGE_H

#include <QString>

#include <vector>

struct Word {
    int id = 0;
    QString languageCode;
    QString term;
    QString exampleSentence;
    QString explanation;
};

struct Meaning {
    int id;
    QString title;
    std::vector<Word> words;
};

#endif // DESKTOP_LANGUAGE_H

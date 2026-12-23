//
// Created by matihue on 13.12.2026.
// Wyszukiwarka - wersja 0.0.1
//

#include "main.h"
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include "utf8.h"
#include <cmath>

namespace fs = std::filesystem;

// inits
struct articleOcur {
    int docIndex;
    std::vector<int> positions;
};

struct token {
    std::string name;
    std::vector<articleOcur> articles;
    // kiedyś rzadkość słowa we wszystkich zbiorach
};

struct docData {
    int index;
    std::string dir;
};

struct sentence {
    int position = 0;
    std::string content;
};


// helpers
void removeInterpunction(std::string& word) {
    word.erase(
    std::remove_if(word.begin(), word.end(), [](unsigned char c) {
        return std::ispunct(c);
    }),
    word.end()
    );
};

void normPlChar(char32_t& c) {
    std::u32string polChars = U"ąćęłńóśźżĄĆĘŁŃÓŚŹŻ";
    std::u32string notPolChars = U"acelnoszzACELNOSZZ";

    std::size_t poz = polChars.find(c);

    if (poz != std::u32string::npos) {
        c = notPolChars[poz];
    }
}

auto exists(const std::string& word, std::vector<token>& tokens) {
    auto wynik = std::find_if(tokens.begin(), tokens.end(),
    [&word](const token& t) {
        return t.name == word;
        }
    );

    return wynik;
}

void alphabeticalSort(std::vector<token>& tokens) {
    std::sort(tokens.begin(), tokens.end(), [](const token& a , const token& b) {
       return a.name < b.name;
    });
}

auto articleExists(std::vector<articleOcur>& articles, int index) {
    auto wynik = std::find_if(articles.begin(), articles.end(),
    [&index](const articleOcur& a) {
        return a.docIndex == index;
        }
    );

    return wynik;
}

void addWord(std::string& word, std::vector<std::string>& strings) {
    removeInterpunction(word);

    if (!word.empty()) {
        strings.push_back(word);
    }

    word.clear();
}

std::vector<token>::iterator binarySearch(const std::string& query, std::vector<token>& tokens) {
    int left = 0;
    if (tokens.empty()) {return tokens.end();}
    int right = static_cast<int>(tokens.size()) - 1;

    while (left <= right) {
        int index = (left + right) / 2;

        if (query > tokens[index].name) {left += (index - left) + 1;}
        else if (query < tokens[index].name) {right -= (right - index) + 1;}
        else {return tokens.begin() + index;}

    }
    return tokens.begin() + left;
}

// tokenizer module
std::vector<std::string> tokenizer(std::string& phrase) {
    std::vector<std::string> strings;

    // czarna magia
    std::u32string unicode = utf8::utf8to32(phrase);

    for (char32_t& c : unicode) {
        normPlChar(c);

        if (c >= U'A' && c <= U'Z') {
            c = c - U'A' + U'a';
        }
    }

    phrase = utf8::utf32to8(unicode);
    // ---------

    std::string word;
    for (unsigned char c : phrase) {

        if (!std::isspace(c)) {
            word += static_cast<char>(c);
        }
        else {
            addWord(word, strings);
        }
    }
    addWord(word, strings);

    return strings;
}


// document tokenizing
std::vector<std::string> tokenizeDocLineReader(std::istream& file) {
    std::vector<std::string> strings;

    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        for (const std::string& word: tokenizer(line)) {
            strings.push_back(word);
        }

    }
    return strings;
}

void tokenizeDocument(const docData& doc, std::vector<token>& tokens) {
    std::ifstream file(doc.dir);
    if (!file.is_open()) {
        std::cerr << "Nie mozna otworzyc pliku: " << doc.dir << '\n';
        return;
    }

    int pos = 0;
    for (std::string& word: tokenizeDocLineReader(file)) {

        auto iter = exists(word, tokens);
        if (iter == tokens.end()) {
            token newToken;
            newToken.name = word;
            newToken.articles.push_back({doc.index, {pos}});
            tokens.push_back(newToken);
        }
        else {
            auto iter2 = articleExists(iter->articles, doc.index);
            if (iter2 != iter->articles.end()) {
                iter2->positions.push_back(pos);
            }
            else {
                iter->articles.push_back({doc.index, {pos}});
            }
        }
        pos++;
    }
}


// initializers
std::vector<docData> createDocs() {
    fs::path folder = fs::current_path().parent_path() / "pliki" ;
    std::vector<docData> documents;

    int index = 0;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.is_regular_file() && entry.path().extension() == ".txt") {
            documents.push_back(docData{index, entry.path().string()});
            index++;
        }
    }

    return documents;
}

std::vector<token> createTokens(const std::vector<docData>& documents) {
    std::vector<token> tokens;

    for (const auto& doc : documents) {
        tokenizeDocument(doc, tokens);
    }

    alphabeticalSort(tokens);
    return tokens;
}


// fuzzy-search module
std::vector<std::string> generateWordParts(const std::string& word) {
    std::vector<std::string> parts;
    int len = static_cast<int>(word.length());

    for (int subLen = 2; subLen <= len; subLen++) {
        for (int startPos  = 0; startPos  <= len - subLen; startPos ++) {
            parts.push_back(word.substr(startPos , subLen));
        }
    }

    return parts;
}

float wordSimilarity(const std::string& word1, const std::string& word2) {
    const auto& shorter = (word1.length() > word2.length()) ? word2 : word1;
    const auto& longer = (word1.length() <= word2.length()) ? word2 : word1;

    if (longer == shorter) {return 1.0;}

    auto longerParts = generateWordParts(longer);
    auto shorterParts = generateWordParts(shorter);

    int similarity = 0;
    int all = 0;

    for (std::string& part: longerParts) {
        auto wynik = std::find_if(shorterParts.begin(), shorterParts.end(),
        [&part](const std::string& w) {
            return w == part;
        });

        if (wynik != shorterParts.end()) {
            similarity += static_cast<int>((*wynik).length());
        }
        all += static_cast<int>(part.length());
    }

    return static_cast<float>(similarity) / static_cast<float>(all);
}

std::vector<std::pair<std::vector<token>::iterator, float>> checkNearWords(std::vector<token>::iterator& iter, const std::string& word, std::vector<token>& tokens) {

    std::vector<std::pair<std::vector<token>::iterator, float>> words;

    for (int i = -5; i < 5; i++) {
        if (iter+i < tokens.begin() || iter+i >= tokens.end()) {
            continue;
        }

        auto similarity = wordSimilarity(word, (iter+i)->name);
        words.emplace_back(iter + i, similarity);
    }

    return words;
}

std::vector<token>::iterator fuzzySearch(const std::string& word, std::vector<token>& tokens) {
    std::string alphabet = "abcdefghijklmnopqrstuvwxyz";

    std::vector<std::pair<std::vector<token>::iterator, int>> allWords;

    auto sortWords = [](auto& words) {
        std::sort(words.begin(), words.end(), [](const auto& a, const auto& b) {
            return a.second > b.second;
        });
    };

    auto nearWords = [](auto& new_word, auto& tokens) {
        auto wynik =  binarySearch(new_word, tokens);
        auto words = checkNearWords(wynik, new_word, tokens);
        return words;
    };

    auto updateWords = [](auto& words, auto& allWords, auto& wage) {
        auto result = std::find_if(allWords.begin(), allWords.end(),
            [&target = words[0].first](const auto& a) {
                return target->name == a.first->name;
            });

        if (result != allWords.end()) {
            result->second+=wage;
        }
        else {
            allWords.emplace_back(words[0].first, wage);
        }
    };

    for (int i = 0; i < word.length(); i++) {
        for (char a : alphabet) {
            std::string new_word = word;
            new_word[i] = a;

            auto words = nearWords(new_word, tokens);
            int wage = (i == 0 ? 1 : 2 );

            sortWords(words);

            if (words[0].first->name == new_word) {
                return words[0].first;
            }

            updateWords(words, allWords, wage);
        }
    }

    for (int i = 0; i < word.length()+1; i++) {
        for (char a : alphabet) {
            std::string new_word = word;
            new_word.insert(i, 1, a);

            auto words = nearWords(new_word, tokens);
            sortWords(words);

            if (words[0].first->name == new_word) {
                return words[0].first;
            }

            int wage = 1;
            updateWords(words, allWords, wage);
        }
    }

    std::sort(allWords.begin(), allWords.end(), [](const auto& a, const auto& b) {
        return a.second > b.second;
    });

    return allWords[0].first;
}


// search module -> do przebudowy, pod nowy algorytm
int search(std::string& query, std::vector<token>& tokens) {
    std::vector<std::string> queryTokens = tokenizer(query);
    std::vector<token> searchTokens;

    for (const std::string& token: queryTokens) {
        auto wynik =  binarySearch(token, tokens);
        if (wynik == tokens.end() && !tokens.empty()) {
            wynik--;
        }
        else if (wynik == tokens.end() && tokens.empty()) {
            return -1;
        }

        if (wynik->name == token) {
            searchTokens.push_back(*wynik);
        }
        else {
            auto bestResult = fuzzySearch(token, tokens);

            searchTokens.push_back(*bestResult);
        }
    }

    struct articleScore {
        int index;
        int score;
    };

    std::vector<articleScore> queryArticles;
    for (const auto& token: searchTokens) {
        for (const auto& article: token.articles) {
            auto wynik = std::find_if(queryArticles.begin(), queryArticles.end(),
                [&article](const articleScore& a) {
                    return a.index == article.docIndex;
                });
            if (wynik == queryArticles.end()) {
                queryArticles.push_back(articleScore{article.docIndex, static_cast<int>(article.positions.size())});
            }
            else {
                wynik->score += static_cast<int>(article.positions.size());
            }
        }
    }

    std::sort(queryArticles.begin(), queryArticles.end(), [](const articleScore& a, const articleScore& b) {
        return a.score > b.score;
    });

    if (queryArticles.empty()) {
        return -1;
    }

    return queryArticles[0].index;
}


// open
void open(int index, std::vector<docData>& documents) {
    auto wynik = std::find_if(documents.begin(), documents.end(),
    [index](const docData& doc) {
        return doc.index == index;
    });

    if (wynik == documents.end()) {
        return;
    }

    std::string command = "start \"\" \"" + wynik->dir + "\"";
    std::system(command.c_str());
}

std::vector<sentence> docSentences(const docData& doc) {
    std::vector<sentence> docSentences;

    std::ifstream file(doc.dir);
    if (!file.is_open()) {
        std::cerr << "Nie mozna otworzyc pliku: " << doc.dir << '\n';
        return docSentences;
    }

    sentence currentSentence;
    char ch;
    bool afterDotAndSpace = false;
    char prevChar = '\0';

    while (file.get(ch)) {
        if (ch == '\n' || ch == '\r') {
            ch = ' ';
        }

        if (afterDotAndSpace && std::isupper(static_cast<unsigned char>(ch))) {
            docSentences.push_back(currentSentence);
            int nextPos = currentSentence.position + static_cast<int>(currentSentence.content.length());
            currentSentence = sentence{nextPos, ""};
            afterDotAndSpace = false;
        } else if (prevChar == '.' && ch == ' ') {
            afterDotAndSpace = true;
        } else if (ch != ' ') {
            afterDotAndSpace = false;
        }

        currentSentence.content.push_back(ch);
        prevChar = ch;
    }

    if (!currentSentence.content.empty()) {
        docSentences.push_back(currentSentence);
    }

    return docSentences;
}

std::string bestSentence(const docData& doc, const std::string& token) {
    auto sentences = docSentences(doc);
    std::pair<sentence, float> best{{}, -1.0f};
    for (auto& sent : sentences) {
        auto pureSentence = tokenizer(sent.content);

        int amount = 0;
        int firstPos = -1;

        for (int i = 0; i < static_cast<int>(pureSentence.size()); ++i) {
            if (pureSentence[i] == token) {
                if (firstPos == -1) {
                    firstPos = i;
                }
                amount++;
            }
        }

        if (firstPos == -1) {continue;}

        float density = static_cast<float>(amount) / static_cast<float>(pureSentence.size());
        float leadInSentenceMultip = 2.0f / (static_cast<float>(firstPos) + 1.0f);

        int sentenceIndex = static_cast<int>(&sent - &sentences[0]);
        float leadOutSentenceMultip = std::sqrt(1.0f / (static_cast<float>(sentenceIndex) + 1.0f));

        float score = density * leadInSentenceMultip * leadOutSentenceMultip;

        if (score > best.second) {
            best.first = sent;
            best.second = score;
        }
    }

    return best.first.content;
}

int main() {
    std::vector<docData> documents = createDocs();
    std::vector<token> tokens = createTokens(documents);

    std::string query;
    std::cin >> query;

    int articleIndex = search(query, tokens);
    std::cout << articleIndex << '\n';
    std::cout << bestSentence(documents[articleIndex], fuzzySearch(query, tokens)->name);

    if (articleIndex != -1) {
        open(articleIndex, documents);
    }
}

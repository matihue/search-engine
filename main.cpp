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
#include <set>
#include <windows.h>
#include <iterator>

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

struct articleScore {
    int index;
    float score;
    std::set<std::string> diffTokens;
    sentence bestSentence;
};

struct chain {
    std::vector<int> positions;
    float score = 0.0f;

    int distance() {
        int smallest = -1;
        int biggest = -1;

        for (const int pos : positions) {
            if (pos < smallest || smallest == -1) {
                smallest = pos;
            }
            if (pos > biggest || biggest == -1) {
                biggest = pos;
            }
        }

        return biggest - smallest - (static_cast<int>((positions.size())-1));
    }
};


// helpers
void removeInterpunction(std::string& word) {
    std::erase_if(word, [](const unsigned char c) {
        return std::ispunct(c);
    });
};

void normPlChar(char32_t& c) {
    std::u32string polChars = U"ąćęłńóśźżĄĆĘŁŃÓŚŹŻ";
    const std::u32string notPolChars = U"acelnoszzACELNOSZZ";

    if (const std::size_t poz = polChars.find(c); poz != std::u32string::npos) {
        c = notPolChars[poz];
    }
}

auto exists(const std::string& word, std::vector<token>& tokens) {
    const auto wynik = std::ranges::find_if(tokens,
        [&word](const token& t) {
            return t.name == word;
        }
    );

    return wynik;
}

void alphabeticalSort(std::vector<token>& tokens) {
    std::ranges::sort(tokens, [](const token& a , const token& b) {
       return a.name < b.name;
    });
}

auto articleExists(std::vector<articleOcur>& articles, int index) {
    auto wynik = std::ranges::find_if(articles,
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
        if (int index = (left + right) / 2; query > tokens[index].name) {left += (index - left) + 1;}
        else if (query < tokens[index].name) {right -= (right - index) + 1;}
        else {return tokens.begin() + index;}

    }
    return tokens.begin() + left;
}

// tokenizer module
std::vector<std::string> tokenizer(std::string& phrase) {
    std::vector<std::string> strings;

    // czarna magia
    std::u32string unicode;
    utf8::utf8to32(
        phrase.begin(), phrase.end(),
        std::back_inserter(unicode)
    );

    for (char32_t& c : unicode) {
        normPlChar(c);

        if (c >= U'A' && c <= U'Z') {
            c = c - U'A' + U'a';
        }
    }

    std::string normalized;
    utf8::utf32to8(
        unicode.begin(), unicode.end(),
        std::back_inserter(normalized)
    );
    phrase = normalized;
    // ---------

    std::string word;
    for (const unsigned char c : phrase) {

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
        if (auto iter = exists(word, tokens); iter == tokens.end()) {
            token newToken;
            newToken.name = word;
            newToken.articles.push_back({.docIndex = doc.index, .positions = {pos}});
            tokens.push_back(newToken);
        }
        else {
            if (auto iter2 = articleExists(iter->articles, doc.index); iter2 != iter->articles.end()) {
                iter2->positions.push_back(pos);
            }
            else {
                iter->articles.push_back({.docIndex = doc.index, .positions = {pos}});
            }
        }
        pos++;
    }
}


// initializers
std::vector<docData> createDocs() {
    const fs::path folder = fs::current_path().parent_path() / "pliki" ;
    std::vector<docData> documents;

    int index = 0;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.is_regular_file() && entry.path().extension() == ".txt") {
            documents.push_back(docData{.index = index, .dir = entry.path().string()});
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
    const int len = static_cast<int>(word.length());

    for (int subLen = 2; subLen <= len; subLen++) {
        for (int startPos  = 0; startPos  <= len - subLen; startPos ++) {
            parts.push_back(word.substr(startPos , subLen));
        }
    }

    if (parts.empty()) {
        parts.push_back(word);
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

constexpr float minimumFuzzySimilarity = 0.10f;

std::vector<std::pair<std::vector<token>::iterator, float>> checkNearWords(const std::vector<token>::iterator& iter, const std::string& word, std::vector<token>& tokens) {

    std::vector<std::pair<std::vector<token>::iterator, float>> words;

    for (int i = -5; i < 5; i++) {
        const int center = static_cast<int>(iter - tokens.begin());
        const int candidate = center + i;

        if (candidate < 0 || candidate >= static_cast<int>(tokens.size())) {
            continue;
        }

        auto candidateIter = tokens.begin() + candidate;
        auto similarity = wordSimilarity(word, candidateIter->name);
        words.emplace_back(candidateIter, similarity);
    }

    return words;
}

std::vector<token>::iterator fuzzySearch(const std::string& word, std::vector<token>& tokens) {
    const std::string alphabet = "abcdefghijklmnopqrstuvwxyz";

    if (tokens.empty()) {
        return tokens.end();
    }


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

    for (int i = 0; i < static_cast<int>(word.length()); i++) {
        for (const char a : alphabet) {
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

    for (int i = 0; i < static_cast<int>(word.length())+1; i++) {
        for (const char a : alphabet) {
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

    std::ranges::sort(allWords, [](const auto& a, const auto& b) {
        return a.second > b.second;
    });

    return allWords[0].first;
}


// open
void open(int index, std::vector<docData>& documents) {
    const auto wynik = std::ranges::find_if(documents,
      [index](const docData& doc) {
          return doc.index == index;
      });

    if (wynik == documents.end()) {
        return;
    }

    const std::string command = R"(start "" ")" + wynik->dir + "\"";
    std::system(command.c_str());
}


// search module
std::vector<sentence> docSentences(const docData& doc) {
    std::vector<sentence> docSentences;

    std::ifstream file(doc.dir);
    if (!file.is_open()) {
        std::cerr << "Nie mozna otworzyc pliku: " << doc.dir << '\n';
        return docSentences;
    }

    const std::string fileContents{
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    };
    std::u32string unicode;
    utf8::utf8to32(
        fileContents.begin(), fileContents.end(),
        std::back_inserter(unicode)
    );
    for (char32_t& ch : unicode) {
        if (ch == U'\n' || ch == U'\r') {
            ch = U' ';
        }
    }

    std::string normalizedContents;
    utf8::utf32to8(
        unicode.begin(), unicode.end(),
        std::back_inserter(normalizedContents)
    );

    sentence currentSentence;
    bool afterDotAndSpace = false;
    char32_t prevChar = U'\0';
    std::size_t bytePosition = 0;

    for (char32_t ch : unicode) {
        const bool isUppercase =
            (ch >= U'A' && ch <= U'Z') ||
            ch == U'Ą' || ch == U'Ć' || ch == U'Ę' || ch == U'Ł' ||
            ch == U'Ń' || ch == U'Ó' || ch == U'Ś' || ch == U'Ź' ||
            ch == U'Ż';

        if (afterDotAndSpace && isUppercase) {
            docSentences.push_back(currentSentence);
            int nextPos = currentSentence.position + static_cast<int>(currentSentence.content.length());
            currentSentence = sentence{nextPos, ""};
            afterDotAndSpace = false;
        } else if (prevChar == U'.' && ch == U' ') {
            afterDotAndSpace = true;
        } else if (ch != U' ') {
            afterDotAndSpace = false;
        }

        const std::size_t codepointLength =
            ch <= 0x7F ? 1 : ch <= 0x7FF ? 2 : ch <= 0xFFFF ? 3 : 4;
        currentSentence.content.append(normalizedContents, bytePosition, codepointLength);
        bytePosition += codepointLength;
        prevChar = ch;
    }

    if (!currentSentence.content.empty()) {
        docSentences.push_back(currentSentence);
    }

    return docSentences;
}

float distBetweenOcurs(const auto& occurrences) {

    std::vector<chain> chains;

    for (int pos : occurrences[0].second) {
        chains.push_back(chain({pos}));
    }

    for (int i = 1; i < occurrences.size(); ++i) {

        // to nie ja zrobiłem, ale działa i chyba rozumiem czemu
        std::vector<chain> newChains;
        for (const chain& chain2: chains) {
            for (int pos : occurrences[i].second) {
                chain copy = chain2;
                copy.positions.push_back(pos);
                newChains.push_back(copy);
            }
        }

        chains = newChains;
    }

    for (chain& chain: chains) {
        int orderScore = 0;
        for (int i = 0; i < static_cast<int>(chain.positions.size())-1; ++i) {
            if (chain.positions[i+1] > chain.positions[i]) {
                ++orderScore;
            };
        }
        chain.score = static_cast<float>(orderScore) / (static_cast<float>(chain.distance()) + 0.25f);
        // alternatywa (niezależnie od kolejności): chain.score = 1.0f / (static_cast<float>(chain.distance()) + 0.25f);
    }

    std::sort(chains.begin(), chains.end(), [](chain& a , chain& b) {
       return a.score > b.score;
    });

    return chains[0].score;
}

float sentenceScore(const std::vector<token>& queryTokens, sentence sent, const int index) {
    auto tokenized = tokenizer(sent.content);

    std::vector<std::pair<std::string, std::vector<int>>> occurrences;

    for (const token& queryToken : queryTokens) {
        for (int i = 0; i < static_cast<int>(tokenized.size()); ++i) {
            if (queryToken.name == tokenized[i]) {
                auto w = std::ranges::find_if(occurrences,
                  [&](const std::pair<std::string, std::vector<int>>& ocur) {
                      return ocur.first == tokenized[i];
                  });
                if (w != occurrences.end()) {
                    w->second.push_back(i);
                }
                else {
                    occurrences.emplace_back(queryToken.name, std::vector<int>{i});
                }
            }
        }
    }
    if (occurrences.empty()) {return 0.0f;}

    float distMultip;
    if (occurrences.size() > 1) {

        distMultip = (static_cast<float>(occurrences.size()) / static_cast<float>(queryTokens.size())) * distBetweenOcurs(occurrences);
    }
    else {distMultip = 1.0f / static_cast<float>(queryTokens.size());};

    // poprawka: liczenie wszystkich wystąpień do gęstości
    int pos = occurrences[0].second[0];
    std::size_t occurrenceCount = 0;
    for (const auto& occurrence : occurrences) {
        occurrenceCount += occurrence.second.size();
        pos = std::min(pos, occurrence.second[0]);
    }

    const float density = static_cast<float>(occurrenceCount) / static_cast<float>(tokenized.size());
    const float leadInSentenceMultip = 2.0f / (static_cast<float>(pos) + 1.0f);
    const float leadOutSentenceMultip = std::sqrt(1.0f / (static_cast<float>(index) + 1.0f));

    const float score = density * leadInSentenceMultip * leadOutSentenceMultip * distMultip;
    return score;
}

std::pair<float, std::pair<float, sentence>> docScore(const docData& doc, const std::vector<token>& queryTokens) {
    const auto sentences = docSentences(doc);
    float docScore = 0.0f;
    float bestSentScore = 0.0f;

    if (sentences.empty()) {
        return std::make_pair(docScore, std::make_pair(bestSentScore, sentence{.position = -1}));
    }

    auto bestSent = sentences[0];

    for (int i = 0; i < static_cast<int>(sentences.size()); ++i) {
        float score = sentenceScore(queryTokens, sentences[i], i);

        if (score > bestSentScore) {
            bestSentScore = score;
            bestSent = sentences[i];
        }

        docScore += score;
    }

    return std::make_pair(docScore, std::make_pair(bestSentScore, bestSent));
}

articleScore search(std::string& query, std::vector<token>& tokens, std::vector<docData>& documents) {
    std::vector<std::string> queryTokens = tokenizer(query);
    std::vector<token> searchTokens;

    // zmiana: usuwane duplikaty niezaleznie od sasiedztwa
    std::set<std::string> seenQueryTokens;
    auto last = std::remove_if(queryTokens.begin(), queryTokens.end(),
      [&seenQueryTokens](const std::string& queryToken) {
          return !seenQueryTokens.insert(queryToken).second;
      });
    queryTokens.erase(last, queryTokens.end());


    if (queryTokens.empty()) {
        return articleScore{.index = -1, .score = 0};
    }

    for (const std::string& token: queryTokens) {
        auto wynik =  binarySearch(token, tokens);
        if (wynik == tokens.end() && !tokens.empty()) {
            --wynik;
        }
        else if (wynik == tokens.end() && tokens.empty()) {
            return articleScore{.index = -1, .score = 0};
        }

        if (wynik->name == token) {
            searchTokens.push_back(*wynik);
        }
        else {
            auto bestResult = fuzzySearch(token, tokens);
            if (bestResult == tokens.end() ||
                wordSimilarity(token, bestResult->name) < minimumFuzzySimilarity) {
                return articleScore{.index = -1, .score = 0};
            }

            searchTokens.push_back(*bestResult);
        }
    }

    auto compareByScore = [](const articleScore& a, const articleScore& b) {
        return a.score > b.score;
    };

    std::vector<articleScore> queryArticles;
    for (const auto& token: searchTokens) {
        for (const auto& article: token.articles) {
            auto wynik = std::ranges::find_if(queryArticles,
              [&article](const articleScore& a) {
                  return a.index == article.docIndex;
              });
            if (wynik == queryArticles.end()) {
                queryArticles.push_back(articleScore{article.docIndex, static_cast<float>(article.positions.size())});
                queryArticles.back().diffTokens.emplace(token.name);
            }
            else {
                wynik->score += static_cast<float>(article.positions.size());
                wynik->diffTokens.emplace(token.name);
            }

        }
    }

    for (auto& article: queryArticles) {
        article.score *= static_cast<float>(article.diffTokens.size());
    }

    std::ranges::sort(queryArticles, compareByScore);

    if (queryArticles.empty()) {
        return articleScore{.index = -1, .score = 0};
    }

    for (articleScore& article: queryArticles) {
        auto docPtr = std::ranges::find_if(documents,
           [&](const docData& doc) {
               return doc.index == article.index;
           });

        if (docPtr == documents.end()) {
            continue;
        }

        auto result = docScore(*docPtr, searchTokens);
        article.score = result.first;
        article.bestSentence = result.second.second;
    }

    std::ranges::sort(queryArticles, compareByScore);

    return queryArticles[0];
}


int main() {
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    
    std::vector<docData> documents = createDocs();
    std::vector<token> tokens = createTokens(documents);

    std::string query;
    std::getline(std::cin, query);

    const articleScore result = search(query, tokens, documents);
    if (result.index == -1) {
        std::cerr << "Error!" << std::endl;
        return 1;
    }

    std::cout << result.index << std::endl;
    std::cout << result.bestSentence.content << std::endl;

    if (result.index != -1) {
        open(result.index, documents);
    }
    return 0;
}

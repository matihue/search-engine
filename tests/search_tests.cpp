#define main search_engine_program_main
#include "../main.cpp"
#undef main

#include <chrono>
#include <stdexcept>

class TestCorpus {
public:
    TestCorpus() {
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = fs::temp_directory_path() / ("search-engine-tests-" + std::to_string(nonce));
        fs::create_directories(directory);

        const std::vector<std::string> contents = {
            "Red green blue. Algorithm sorts integers.\n",
            "Green red blue. Fuzzy matching repairs typos.\n",
            "Astronomy studies planets.\n",
            "Łódź hosts observatories.\n"
        };

        for (std::size_t index = 0; index < contents.size(); ++index) {
            const fs::path path = directory / ("doc" + std::to_string(index) + ".txt");
            std::ofstream file(path, std::ios::binary);
            if (!file || !(file << contents[index])) {
                throw std::runtime_error("Could not create test document: " + path.string());
            }
            documents.push_back({static_cast<int>(index), path.string()});
        }

        tokens = createTokens(documents);
    }

    ~TestCorpus() {
        std::error_code error;
        fs::remove_all(directory, error);
    }

    std::vector<token> tokens;
    std::vector<docData> documents;

private:
    fs::path directory;
};

struct FuzzySample {
    std::string query;
    std::string expectedToken;
};

void evaluateFuzzyThresholds(TestCorpus& corpus, int& checks, int& failures) {
    const std::vector<FuzzySample> samples = {
        {"algoritm", "algorithm"},
        {"algorithn", "algorithm"},
        {"astrnomy", "astronomy"},
        {"planetz", "planets"},
        {"zzzxq", ""},
        {"qwerty", ""},
        {"xylophone", ""},
        {"unrelated", ""}
    };
    const std::vector<float> thresholds = {0.0f, 0.05f, 0.10f, 0.15f, 0.20f, 0.21f, 0.50f};

    struct Measurement {
        FuzzySample sample;
        std::string candidate;
        float similarity;
    };

    std::vector<Measurement> measurements;
    for (const auto& sample : samples) {
        auto candidate = fuzzySearch(sample.query, corpus.tokens);
        const std::string candidateName =
            candidate == corpus.tokens.end() ? "" : candidate->name;
        const float similarity = candidate == corpus.tokens.end()
            ? 0.0f
            : wordSimilarity(sample.query, candidateName);
        measurements.push_back({sample, candidateName, similarity});
        std::cout << "FUZZY " << sample.query << " -> "
                  << (candidateName.empty() ? "<none>" : candidateName)
                  << " (" << similarity << ")\n";
    }

    for (const float threshold : thresholds) {
        int truePositives = 0;
        int falsePositives = 0;
        int falseNegatives = 0;
        int trueNegatives = 0;

        for (const auto& measurement : measurements) {
            const bool expectedMatch = !measurement.sample.expectedToken.empty();
            const bool accepted = !measurement.candidate.empty() &&
                measurement.similarity >= threshold;
            const bool correctCandidate =
                !expectedMatch || measurement.candidate == measurement.sample.expectedToken;

            if (expectedMatch && accepted && correctCandidate) {
                ++truePositives;
            } else if (expectedMatch) {
                ++falseNegatives;
            } else if (accepted) {
                ++falsePositives;
            } else {
                ++trueNegatives;
            }
        }

        const float precision = truePositives + falsePositives == 0
            ? 0.0f
            : static_cast<float>(truePositives) /
                static_cast<float>(truePositives + falsePositives);
        const float recall = static_cast<float>(truePositives) /
            static_cast<float>(truePositives + falseNegatives);
        std::cout << "THRESHOLD " << threshold << ": TP=" << truePositives
                  << " FP=" << falsePositives << " FN=" << falseNegatives
                  << " TN=" << trueNegatives << " precision=" << precision * 100.0f
                  << "% recall=" << recall * 100.0f << "%\n";

        if (threshold == minimumFuzzySimilarity) {
            ++checks;
            if (truePositives != 4 || falsePositives != 0 ||
                falseNegatives != 0 || trueNegatives != 4) {
                std::cerr << "FAIL: selected fuzzy threshold does not separate the validation sample\n";
                ++failures;
            }
        }
    }
}

void expectSearchResult(
    TestCorpus& corpus,
    const std::string& label,
    const std::string& query,
    const int expectedIndex,
    const std::string& expectedSentence,
    int& checks,
    int& failures
) {
    ++checks;
    std::string mutableQuery = query;
    const articleScore result = search(mutableQuery, corpus.tokens, corpus.documents);
    const bool expectedHit = expectedIndex >= 0;
    const bool scoreMatches = expectedHit ? result.score > 0.0f : result.score == 0.0f;
    const bool sentenceMatches = !expectedHit ||
        result.bestSentence.content.find(expectedSentence) != std::string::npos;

    if (result.index != expectedIndex || !scoreMatches || !sentenceMatches) {
        std::cerr << "FAIL: " << label << " (query=\"" << query << "\"): expected document "
                  << expectedIndex << " with " << (expectedHit ? "a positive score" : "no score")
                  << (expectedHit ? " and sentence containing \"" + expectedSentence + "\"" : "")
                  << ", got document " << result.index << " with score " << result.score
                  << " and sentence \"" << result.bestSentence.content << "\"\n";
        ++failures;
        return;
    }

    std::cout << "PASS: " << label << " -> document " << result.index << '\n';
}

int main() {
    TestCorpus corpus;
    int checks = 0;
    int failures = 0;

    evaluateFuzzyThresholds(corpus, checks, failures);

    expectSearchResult(corpus, "exact single-term query", "algorithm", 0, "Algorithm sorts integers.", checks, failures);
    expectSearchResult(corpus, "Polish diacritic normalization", "Łódź", 3, "Łódź hosts observatories.", checks, failures);
    expectSearchResult(corpus, "multi-term query in document order", "red green", 0, "Red green blue.", checks, failures);
    expectSearchResult(corpus, "multi-term query in reverse document order", "green red", 1, "Green red blue.", checks, failures);
    expectSearchResult(corpus, "single-character insertion typo", "algoritm", 0, "Algorithm sorts integers.", checks, failures);
    expectSearchResult(corpus, "single-character substitution typo", "algorithn", 0, "Algorithm sorts integers.", checks, failures);
    expectSearchResult(corpus, "single-character insertion typo", "astrnomy", 2, "Astronomy studies planets.", checks, failures);
    expectSearchResult(corpus, "single-character substitution typo", "planetz", 2, "Astronomy studies planets.", checks, failures);
    expectSearchResult(corpus, "empty query", "", -1, "", checks, failures);
    expectSearchResult(corpus, "punctuation-only query", "!!!", -1, "", checks, failures);
    expectSearchResult(corpus, "unrelated query has no result", "zzzxq", -1, "", checks, failures);
    expectSearchResult(corpus, "unrelated query has no result", "qwerty", -1, "", checks, failures);
    expectSearchResult(corpus, "unrelated query has no result", "xylophone", -1, "", checks, failures);
    expectSearchResult(corpus, "unrelated query has no result", "unrelated", -1, "", checks, failures);

    std::cout << (checks - failures) << "/" << checks << " search checks passed\n";
    return failures == 0 ? 0 : 1;
}

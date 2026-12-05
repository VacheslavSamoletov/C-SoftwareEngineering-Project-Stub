#include "naive_model.hpp"

#include <stdexcept>

namespace vol {

void NaiveModel::fit(const std::vector<double>& rv) {
    if (rv.empty()) {
        throw std::invalid_argument("NaiveModel::fit: empty RV window");
    }
    last_ = rv.back();
}

double NaiveModel::forecast() const {
    if (!last_) {
        throw std::logic_error("NaiveModel::forecast: called before fit()");
    }
    return *last_;
}

std::string NaiveModel::name() const {
    return "naive";
}

std::vector<std::pair<std::string, double>> NaiveModel::params() const {
    return {};
}

}  // namespace vol

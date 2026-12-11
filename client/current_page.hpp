#pragma once

#include "elements/elements.hpp"
#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <mutex>

class current_page {
    public:
    static current_page& instance () {
        static current_page cur_p;
        return cur_p;
    } 
    void set_page (std::unique_ptr<elements> els) {
        previous = std::move(page_elements);
        next_page = std::move(els);
    }
    void back () {
        set_page(std::move(previous));
    }
    void render ();
    void start_operation (std::string label, std::function<void(std::atomic<float>&)> task);
    void set_operation_file (std::string file_name);
    void wait_for_operation ();
    bool operation_active () const {
        return operation.valid() || static_cast<bool>(pending_operation);
    }
    bool run = true;
    void clear () {
        previous.reset();
        next_page.reset();
        page_elements.reset();
    }
    private:
    std::unique_ptr<elements> page_elements;
    std::unique_ptr<elements> next_page;
    std::unique_ptr<elements> previous;
    std::atomic<float> operation_progress{0.0f};
    std::future<void> operation;
    std::function<void(std::atomic<float>&)> pending_operation;
    std::string operation_label;
    mutable std::mutex operation_file_mutex;
    std::string operation_file;
    std::string operation_error;
    current_page () {};
    current_page (const current_page& c) = delete;
    current_page& operator=(const current_page& c) = delete;
    current_page (current_page&& c) = delete;
    current_page& operator=(current_page&& c) = delete;
};
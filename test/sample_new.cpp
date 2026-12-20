// inventory.cpp - a small stock list
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

struct Item {
    std::string name;
    int count;
    double price;
};

void printItem(const Item& item) {
    std::cout << item.name << ": " << item.count << " x " << item.price << "\n";
}

// Value of everything in stock
double total(const std::vector<Item>& items) {
    double sum = 0;
    for (const Item& item : items)
        sum += item.count * item.price;
    return sum;
}

int main() {
    std::vector<Item> items;
    items.push_back({"Pen", 10, 1.5});
    items.push_back({"Notebook", 4, 3.0});
    items.push_back({"Eraser", 25, 0.5});

    std::sort(items.begin(), items.end(),
              [](const Item& a, const Item& b) { return a.name < b.name; });

    for (const Item& item : items)
        printItem(item);

    std::cout << "Total: " << total(items) << "\n";
    return 0;
}

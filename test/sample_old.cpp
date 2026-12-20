// inventory.cpp - a small stock list
#include <iostream>
#include <string>
#include <vector>

struct Item {
    std::string name;
    int count;
    double price;
};

void printItem(const Item& item) {
    std::cout << item.name << ": " << item.count << "\n";
}

double total(const std::vector<Item>& items) {
    double sum = 0;
    for (int i = 0; i < items.size(); i++)
        sum += items[i].price;
    return sum;
}

void debugDump(const std::vector<Item>& items) {
    std::cout << "items: " << items.size() << "\n";
}

int main() {
    std::vector<Item> items;
    items.push_back({"Pen", 10, 1.5});
    items.push_back({"Notebook", 4, 3.0});

    for (int i = 0; i < items.size(); i++)
        printItem(items[i]);

    debugDump(items);
    std::cout << "Total: " << total(items) << "\n";
    return 0;
}

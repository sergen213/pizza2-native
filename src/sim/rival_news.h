#pragma once
// Letters that tell the user what computer players have done.
#include <cstdint>

namespace pc2::sim {
struct Company;
struct Person;
struct Restaurant;

void suggest_warehouse();                                       // once: two restaurants, no warehouse
void tell_no_money_for_furniture(Restaurant&);
void tell_company_lost(Company&, bool own);
enum class Protection { Starts, Ends, Taken };                  // Taken: by another company
void tell_of_protection(Protection, Company& other);
void tell_of_demand(Company& by, int32_t price);
void tell_of_killing(Restaurant&, Person& employee);
} // namespace pc2::sim

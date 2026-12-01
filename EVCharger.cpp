#include <iostream>
#include <iomanip>
#include <cstdlib>
#include <string>
#include <cstring>

using namespace std;

// From VM
struct calc
{
	// array is 6 numbers, [0] is for if it could make change, [1] is $5, [2] is $1, [3] is Quarters, [4] is Dimes, [5] is Nickels
	int answer[6];

};

class Driver
{
	// Could include carPlate as a vector (for drivers with multiple EVs)
private:
	string password;
	string carPlate;
public:
	string userName;
	int chargeSpot;
	double chargePercent;

	Driver()
	{
		userName = "defaultDan";
		password = "hunter2";

		carPlate = "ABCD-1234";
		chargeSpot = 0;
		chargePercent = 0.01;
	}

	Driver(string u, string p, string carp)
	{
		userName = u;
		password = p;

		carPlate = carp;
		chargeSpot = 0;
		chargePercent = 0.01;
	}

	// User Info Functions
	string getPword()
	{
		return password;
	}

	string getPlateNo()
	{
		//TODO: Implement collision detection+handling (1234-1, 1234-2)
		string partPlate = carPlate;

		// Censors everything except the last 4 characters of the car plate #
		for (int i = 0; i < carPlate.size() - 5; i++)
		{
			partPlate[i] = '*';
		}

		return partPlate;
	}

	void setPword(string pw)
	{
		password = pw;
	}

	void setUserName(string u)
	{
		userName = u;
	}

	// Car charge functions
	int findSpot()
	{
		
		int newSpot = 0;

		// TODO: Code for finding(?) the nearest spot that isn't occupied, return that spot

		return newSpot;
	}

	void setSpot(int ns)
	{
		// Sets the driver's current spot to the spot they have parked in (to be input by the user)
		chargeSpot = ns;
	}

	void setCharge(double pct)
	{
		// Sets the driver's charge percent to the input value after checking for and fixing impossible values.
		if (pct > 100.0)
		{
			pct = 100.0;
		}

		if (pct < 0.0)
		{
			pct = 0.0;
		}
		chargePercent = pct;
	}

	void costEst(double cc)
	{
		//Estimates the cost of charging the EV, then prints the estimate to console.
		double estimate = 0.0;

		estimate = cc * (100.0 - chargePercent);

		
		cout << setprecision(2) << "It will cost about $" << estimate << " to charge your vehicle to full battery." << endl;
	}

	// Parking Lot/Queue functions

	void joinQueue()
	{
		// TODO: Add Parking Lot class, join queue of said lot.
		// This might be an int function so the driver can be directed to a specific spot
	}

	void leaveSpot()
	{
		// 0 is the default value for charging spot, will indicate not being at a charging spot.
		chargeSpot = 0;
	}

	void reserveSpot(int rs)
	{
		bool spotResd = true;
		// TODO: Add Parking Lot class, change status of reserved spot to reserved.
		if (spotResd)
		{
			cout << "Charging spot #" << rs << " has been reserved!" << endl;
		}
		else
		{
			cout << "Charging spot #" << rs << " couldn't be reserved..." << endl;
		}
	}

	void viewQueue()
	{
		// TODO: Add Parking Lot class, probably have a function that calls getPlateNo from drivers in queue.
	}


};

class Admin
{
private:
	string password;
	bool verified;
public:
	string userName;
	
	string getPWord()
	{
		return password;
	}

	bool getVer()
	{
		return verified;
	}

	void queueKick()
	{
		// TODO: Code to remove driver from queue
	}

	void seeReport()
	{
		// TODO: Code for viewing weekly report
	}

	void setTimeLimit()
	{
		// TODO: Code for setting time limit on charging spots (may need class for the lot/spots)
	}

	void closeSpot()
	{
		// TODO: Code for closing a spot (may need class for the lot/spots)
	}

};

string readPword(string orig)
{
	string password = "";
	
	for (int i = 0; i < orig.size(); i++)
	{
		// If the selected character of the original is alphanumeric or punctuation, appends it to password, otherwise exits the loop.
		if (isalnum(orig[i]) || ispunct(orig[i]) )
		{
			password += orig[i];
		}
		else
		{
			break;
		}

	}

	// cout << "===DEBUG: password is " << password << endl;

	return password;
}



// From VM
// Function to convert string to lowercase
string wordToLow(string orig)
{
	string lows = "";

	for (int i = 0; i < orig.size(); i++)
	{
		lows += tolower(orig[i]);
	}

	// cout << "===DEBUG: lows is " << lows << endl;

	return lows;
}

// From VM
// Function to Split String #1, First part to command
string lineToCom(string orig)
{
	string demand = "";

	for (int i = 0; i < orig.size(); i++)
	{
		// If the selected character of the original is alphanumeric, appends it to demand, otherwise exits the loop.
		if (isalnum(orig[i]))
		{
			demand += orig[i];
		}
		else
		{
			break;
		}

	}

	// cout << "===DEBUG: demand is " << demand << endl;

	return demand;
}

// From VM
// Function to Split String #2, Second part to parameter #1
string lineToSpec(string orig)
{
	string specify = "";
	int checker = 0;

	for (int i = 0; i < orig.size(); i++)
	{
		if (isalnum(orig[i]) && checker == 0)
		{
			continue;
		}
		else if (!isalnum(orig[i]) && checker == 0)
		{
			//Set checker to 1, skip the non alphanumeric
			checker++;
			continue;
		}

		// If the selected character of the original is alphanumeric, appends it to demand, otherwise exits the loop.
		if (isalnum(orig[i]) && checker == 1)
		{
			specify += orig[i];
		}
		else if (!isalnum(orig[i]) && checker == 1)
		{
			// If on the second set of alphanumeric characters, stop when finding a non-alnum char
			break;
		}

	}

	// cout << "===DEBUG: specify is " << specify << endl;

	return specify;
}

// From VM
// Function to Split String #3, Third part to parameter #2
string lineToDet(string orig)
{
	string detail = "";
	int checker = 0;

	for (int i = 0; i < orig.size(); i++)
	{
		if (isalnum(orig[i]) && checker <= 1)
		{
			continue;
		}
		else if (!isalnum(orig[i]) && checker <= 1)
		{
			// Checker is incremented, skip the non alphanumeric
			checker++;
			continue;
		}

		// If the selected character of the original is alphanumeric, appends it to demand, otherwise exits the loop.
		if (isalnum(orig[i]) && checker == 2)
		{
			detail += orig[i];
		}
		else if (!isalnum(orig[i]) && checker == 2)
		{
			// If on the third set of alphanumeric characters, stop when finding a non-alnum char
			break;
		}

	}

	// cout << "===DEBUG: detail is " << detail << endl;

	return detail;
}

// From VM
// Function which converts command string to option [Service Mode]
int comToOptS(string orig)
{
	int opt = 0;

	if (orig == "help")
	{
		opt = 1;
	}
	else if (orig == "lock")
	{
		opt = 2;
	}
	else if (orig == "status")
	{
		opt = 3;
	}
	else if (orig == "addcola")
	{
		opt = 4;
	}
	else if (orig == "addcup")
	{
		opt = 5;
	}
	else if (orig == "addcoin")
	{
		opt = 6;
	}
	else if (orig == "remcoin")
	{
		opt = 7;
	}
	else if (orig == "addbill")
	{
		opt = 8;
	}
	else if (orig == "rembill")
	{
		opt = 9;
	}
	else
	{
		opt = 0;
	}

	return opt;
}

// From VM
// Function which converts command string to option [Normal Mode]
int comToOptN(string orig)
{
	int opt = 0;

	if (orig == "help")
	{
		opt = 1;
	}
	else if (orig == "unlock")
	{
		opt = 2;
	}
	else if (orig == "coin")
	{
		opt = 3;
	}
	else if (orig == "bill")
	{
		opt = 4;
	}
	else if (orig == "buy")
	{
		opt = 5;
	}
	else
	{
		opt = 0;
	}

	return opt;
}

// From VM
// Function which counts up money, returns the new total
int tallyMoney(int ni, int di, int qu, int gw, int al)
{
	int granTotal = 0;

	// 5*nickels + 10*dimes + 25*quarters + 100*singles + 500*fives
	granTotal = (5 * ni) + (10 * di) + (25 * qu) + (100 * gw) + (500 * al);

	return granTotal;
}

// From VM
struct calc makeChange(int paid, int ni, int di, int qu, int gw, int al)
{
	//cout << paid << " to start=== \n";
	struct calc change;
	paid -= 75;
	//cout << paid << " after charge=== \n";

	int exDi = 0;
	int exNi = 0;
	int exQu = 0;

	for (int i = 0; i < 6; i++)
	{
		// For switch abomination that makes change via greedy algorithm
		switch (i)
		{
		case 0:
		{
			// If all remaining $5 aren't enough to make change...
			if (paid - (500 * al) > 0)
			{
				paid -= 500 * al;
				change.answer[5] = al;
			}
			else
			{
				// Calculate how many $5 bills are needed to make change, subtract that monetary value from paid
				change.answer[5] = paid / 500;
				paid -= change.answer[5] * 500;
			}
			//cout << paid << " remaining=== \n";
		}
		break;

		case 1:
		{
			// If all remaining $1 aren't enough to make change...
			if (paid - (100 * gw) > 0)
			{
				paid -= 100 * gw;
				change.answer[4] = gw;
			}
			else
			{
				// Calculate how many $1 bills are needed to make change, subtract that monetary value from paid
				change.answer[4] = paid / 100;
				paid -= change.answer[4] * 100;
			}
			//cout << paid << " remaining=== \n";
		}
		break;

		case 2:
		{
			if (paid - (25 * qu) > 0)
			{
				paid -= 25 * qu;
				change.answer[3] = qu;
			}
			else
			{
				change.answer[3] = paid / 25;
				paid -= change.answer[3] * 25;
			}
			//cout << paid << " remaining=== \n";
			// Subtract quarters for later calc
			qu -= change.answer[3];
		}
		break;

		case 3:
		{
			if (paid - (10 * di) > 0)
			{
				paid -= 10 * di;
				change.answer[2] = di;
			}
			else
			{
				change.answer[2] = paid / 10;
				paid -= change.answer[2] * 10;
			}
			//cout << paid << " remaining=== \n";
			// Subtract dimes for later calc
			di -= change.answer[2];
		}
		break;

		case 4:
		{
			if (paid - (5 * ni) > 0)
			{
				paid -= 5 * ni;
				change.answer[1] = ni;
			}
			else
			{
				change.answer[1] = paid / 5;
				paid -= change.answer[1] * 5;
			}
			//cout << paid << " remaining=== \n";
			// Subtract nickels for later calc
			ni -= change.answer[1];
		}
		break;

		case 5:
		{
			if (paid == 0)
				change.answer[0] = 1;    // If change was made
			else
				change.answer[0] = 0;    // If change was not made
		}
		break;

		}
	}

	/*
	cout << "Change consists of " << change.answer[5] << " $5 bills, " << change.answer[4] << " $1 bills, "
		<< change.answer[3] << " quarters, " << change.answer[2] << " dimes, and " << change.answer[1] << " nickels. \n";

	if (change.answer[0] == 0)
		cout << "Change was not successfully made.\n"; */

		// Double check for quarter confounding cases. If change was not made...
	if (change.answer[0] == 0)
	{
		// If there is at least 1 quarter in the solution...
		if (change.answer[3] >= 1)
		{
			// Remove 1 quarter from solution
			change.answer[3] -= 1;
			paid += 25;
			qu += 1;

			for (int i = 0; i < 4; i++)
			{
				// For switch abomination that makes change via shuffled greedy algorithm (Dimes -> Nickels -> Quarters)
				switch (i)
				{
				case 0:
				{
					// Calculate remaining dimes (extra dimes = dimes - returned dimes)
					exDi = di - change.answer[2];

					// If all remaining dimes aren't enough to make change...
					if (paid - (10 * exDi) > 0)
					{
						paid -= 10 * exDi;
						change.answer[2] += exDi;
					}
					else
					{

						exDi = paid / 10;
						change.answer[2] += exDi;
						paid -= exDi * 10;
					}
					//cout << paid << " remaining=== \n";
				}
				break;

				case 1:
				{
					// Calculate remaining nickels (extra nickels = nickels - returned nickels)
					exNi = ni - change.answer[1];

					// If all remaining nickels aren't enough to make change...
					if (paid - (5 * exNi) > 0)
					{
						paid -= 5 * exNi;
						change.answer[1] += exNi;
					}
					else
					{
						exNi = paid / 5;
						change.answer[1] += exNi;
						paid -= exNi * 5;
					}
					//cout << paid << " remaining=== \n";
				}
				break;

				case 2:
				{

					// Calculate remaining dimes (extra dimes = dimes - returned dimes)
					exQu = qu - change.answer[3];
					if (paid - (25 * exQu) > 0)
					{
						paid -= 25 * exQu;
						change.answer[3] += exQu;
					}
					else
					{
						exQu = paid / 25;
						change.answer[3] += exQu;
						paid -= exQu * 25;
					}
					//cout << paid << " remaining=== \n";
				}
				break;

				case 3:
				{
					if (paid == 0)
						change.answer[0] = 1;    // If change was made
					else
						change.answer[0] = 0;    // If change was not made
				}
				break;
				}
			}
		}
	}

	/* cout << "Change consists of " << change.answer[5] << " $5 bills, " << change.answer[4] << " $1 bills, "
		<< change.answer[3] << " quarters, " << change.answer[2] << " dimes, and " << change.answer[1] << " nickels. \n";

	if (change.answer[0] == 0)
		cout << "Change was not successfully made.\n"; */

	return change;
}


int main()
{
	// From VM
	int depMoney = 0; // Money deposited, money will be stored as an integer where 1 = $0.01 and 100 = $1.00 to avoid floating point errors
	int invMoney; // Money in inventory, 100 = $1.00

	int stockNickel = 6; // Nickels in machine
	int stockDimes = 3; // Dimes in machine
	int stockQuart = 5; // Quarters in machine

	int invGeorge = 3; // 1 Dollar Bills in machine
	int invAbe = 1; // 5 Dollar Bills in machine

	int colaCans = 6; // Cans of Coca Cola
	int pepsiCans = 7; // Cans of Pepsi
	int rcCans = 4; // Cans of RC
	int joltCans = 5; // Cans of Jolt
	int faygoCans = 6; // Cans of Faygo
	int invCups = 5; // Cups in inventory

	int serQ; // Service Quantity - Used for adding/removing inventory in service mode

	// From VM
	bool inService = true; // Service Mode or Normal Mode

	string wholeLine; // Input Line
	string order;	// Command
	string specific; // Parameter
	string details; // Parameter 2

	string thePass = "DimeaD12";

	int option = 0;

	struct calc reggie; //Struct for passing array from function

	// From VM
	// Initial command entry is in service mode
	cout << "Please Enter a command and its parameter \n"
		<< "(Type Help for a list of commands, EXIT to quit)\n"
		<< "[SERVICE MODE]>";

	getline(cin, wholeLine);

	order = lineToCom(wholeLine);
	// Make commands case insensitive
	order = wordToLow(order);

	specific = lineToSpec(wholeLine);
	details = lineToDet(wholeLine);

	option = comToOptS(order);

	// From VM
	while (order != "exit")
	{


		if (inService)
		{
			switch (option)
			{
			case 1:
			{
				// Help Menu
				if (inService)
				{
					//Service Mode Help Menu
					cout << "Help Menu - Service Mode" << endl;
					cout << "help - Opens the help menu" << endl;
					cout << "lock <password> - Locks the vending machine and switches to Normal Mode if the correct password is input" << endl;
					cout << "status - Reviews the inventory of the vending machine" << endl;
					cout << "addcola <brand> <quantity> - Add soda cans to the vending machine" << endl;
					cout << "addcup <quantity> - Add cups to the vending machine" << endl;
					cout << "addcoin <type> <quantity> - Add coins to the vending machine" << endl;
					cout << "remcoin <type> <quantity> - Remove coins from the vending machine" << endl;
					cout << "addbill <type> <quantity> - Add bills to the vending machine" << endl;
					cout << "rembill <type> <quantity> - Remove bills from the vending machine" << endl;
					cout << "exit - Exit the program" << endl;

				}
				else
				{
					//Normal Mode Help Menu - This shouldn't show up, as this switch statement must be entered in service mode
					cout << "Help Menu? Normal Mode" << endl;
				}
			}
			break;

			case 2:
			{
				// Lock
				if (specific == thePass)
				{
					// Switch operation mode to Normal Mode
					inService = false;
				}
				else
				{
					cout << "Incorrect password." << endl;
				}
			}
			break;

			case 3:
			{
				// Status

				// Tally Money
				invMoney = tallyMoney(stockNickel, stockDimes, stockQuart, invGeorge, invAbe);

				// Print status menu
				cout << "Amount Deposited: $" << invMoney / 100 << "." << (((invMoney % 100) > 9) ? "" : "0") << (invMoney % 100) << endl;
				cout << "Inserted Money: $" << depMoney / 100 << "." << (((depMoney % 100) > 9) ? "" : "0") << (depMoney % 100) << endl;
				cout << "Total One Dollar Bills: " << invGeorge << endl;
				cout << "Total Five Dollar Bills: " << invAbe << endl;
				cout << "Total Nickels: " << stockNickel << endl;
				cout << "Total Dimes: " << stockDimes << endl;
				cout << "Total Quarters: " << stockQuart << endl;
				cout << "Total Coke: " << colaCans << endl;
				cout << "Total Pepsi: " << pepsiCans << endl;
				cout << "Total RC: " << rcCans << endl;
				cout << "Total Jolt: " << joltCans << endl;
				cout << "Total Faygo: " << faygoCans << endl;
				cout << "Total Cups: " << invCups << endl;

			}
			break;

			case 4:
			{

				// Add Cola
				// Convert details string to integer, set service quantity to input value (with invalid argument handling)
				try {
					serQ = stoi(details);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					specific = wordToLow(specific);
					if (specific == "cola")
					{
						// Coca-Cola Inserted
						cout << "Inserting " << serQ << " cans of Coca-Cola..." << endl;
						colaCans += serQ;
					}
					else if (specific == "pepsi")
					{
						// Pepsi Inserted
						cout << "Inserting " << serQ << " cans of Pepsi..." << endl;
						pepsiCans += serQ;
					}
					else if (specific == "rc")
					{
						// RC Inserted
						cout << "Inserting " << serQ << " cans of RC..." << endl;
						rcCans += serQ;
					}
					else if (specific == "jolt")
					{
						// Jolt Inserted
						cout << "Inserting " << serQ << " cans of Jolt..." << endl;
						joltCans += serQ;
					}
					else if (specific == "faygo")
					{
						// Faygo Inserted
						cout << "Inserting " << serQ << " cans of Faygo..." << endl;
						faygoCans += serQ;
					}
					else
					{
						// Invalid Soda Insertion
						cout << "That type of soda isn't sold here.\n";
					}

				}

				// Reset serQ
				serQ = 0;
			}
			break;

			case 5:
			{

				// Add Cups
				try {
					serQ = stoi(specific);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					cout << "Inserting " << serQ << " Cups..." << endl;
					invCups += serQ;
				}

			}
			break;

			case 6:
			{

				// Add Coins

				// Convert details string to integer, set service quantity to input value (with invalid argument handling)
				try {
					serQ = stoi(details);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					specific = wordToLow(specific);
					if (specific == "5" || specific == "nickel")
					{
						// Nickel(s) Inserted
						cout << "Inserting " << serQ << " nickels..." << endl;
						stockNickel += serQ;
					}
					else if (specific == "10" || specific == "dime")
					{
						// Dime(s) Inserted
						cout << "Inserting " << serQ << " dimes..." << endl;
						stockDimes += serQ;
					}
					else if (specific == "25" || specific == "quarter")
					{
						// Quarter(s) Inserted
						cout << "Inserting " << serQ << " quarters..." << endl;
						stockQuart += serQ;
					}
					else
					{
						// Invalid Coin Insertion
						cout << "Unacceptable coin.\n";
					}

				}

				// Reset serQ
				serQ = 0;

			}
			break;

			case 7:
			{

				// Remove Coins
				// Convert details string to integer, set service quantity to input value (with invalid argument handling)
				try {
					serQ = stoi(details);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					specific = wordToLow(specific);
					if (specific == "5" || specific == "nickel")
					{
						if (stockNickel >= serQ)
						{
							// Nickel(s) Removed
							cout << "Removing " << serQ << " nickels..." << endl;
							stockNickel -= serQ;
						}
						else
						{
							cout << "There aren't enough nickels to remove!" << endl;
						}

					}
					else if (specific == "10" || specific == "dime")
					{
						if (stockDimes >= serQ)
						{
							// Dime(s) Removed
							cout << "Removing " << serQ << " dimes..." << endl;
							stockDimes -= serQ;
						}
						else
						{
							cout << "There aren't enough dimes to remove!" << endl;
						}
					}
					else if (specific == "25" || specific == "quarter")
					{
						if (stockQuart >= serQ)
						{
							// Quarter(s) Removed
							cout << "Removing " << serQ << " quarters..." << endl;
							stockQuart -= serQ;
						}
						else
						{
							cout << "There aren't enough quarters to remove!" << endl;
						}
					}
					else
					{
						// Invalid Coin Removal
						cout << "That coin isn't here.\n";
					}

				}

				// Reset serQ
				serQ = 0;
			}
			break;

			case 8:
			{

				// Add Bills
				// Convert details string to integer, set service quantity to input value (with invalid argument handling)
				try {
					serQ = stoi(details);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					specific = wordToLow(specific);
					if (specific == "1")
					{
						// Insert $1
						cout << "Inserting " << serQ << " $1 Bills..." << endl;
						invGeorge += serQ;
					}
					else if (specific == "5")
					{
						// Insert $5
						cout << "Inserting " << serQ << " $5 Bills..." << endl;
						invAbe += serQ;
					}
					else
					{
						// Invalid Bill Insertion
						cout << "Unacceptable bill.\n";
					}
				}

			}
			break;

			case 9:
			{

				// Remove Bills
				try {
					serQ = stoi(details);
				}
				catch (const invalid_argument&) {
					cout << "Invalid quantity. \n";
					serQ = 0;
				}

				// If quantity is negative (which is not possible), set quantity to 0.
				if (serQ < 0)
				{
					cout << "Impossible quantity. \n";
					serQ = 0;
				}

				if (serQ > 0)
				{
					specific = wordToLow(specific);
					if (specific == "1")
					{
						if (invGeorge >= serQ)
						{
							// $1 Bill(s) Removed
							cout << "Removing " << serQ << " $1 Bills..." << endl;
							invGeorge -= serQ;
						}
						else
						{
							cout << "There aren't enough $1 Bills to remove!" << endl;
						}

					}
					else if (specific == "5")
					{
						if (invAbe >= serQ)
						{
							// $5 Bill(s) Removed
							cout << "Removing " << serQ << " $5 Bills..." << endl;
							invAbe -= serQ;
						}
						else
						{
							cout << "There aren't enough $5 Bills to remove!" << endl;
						}
					}
					else
					{
						// Invalid Bill Insertion
						cout << "That bill isn't here.\n";
					}
				}

			}
			break;

			default:
			{
				cout << "Invalid command" << endl;
			}

			}

			// Loops into a service mode input if not locked
			if (inService)
			{
				cout << "[SERVICE MODE]>";
				getline(cin, wholeLine);

				order = lineToCom(wholeLine);
				// Make commands case insensitive
				order = wordToLow(order);

				specific = lineToSpec(wholeLine);
				details = lineToDet(wholeLine);

				//Replace this with the option function
				option = comToOptS(order);

			}
			// Loops into a normal mode input if locked
			else if (!inService)
			{
				cout << "[NORMAL MODE]>";
				getline(cin, wholeLine);

				order = lineToCom(wholeLine);
				// Make commands case insensitive
				order = wordToLow(order);

				specific = lineToSpec(wholeLine);
				details = lineToDet(wholeLine);
				//Replace this with the option function
				option = comToOptN(order);
			}

		}
		else if (!inService)
		{
			switch (option)
			{
			case 1:
			{
				// Help Menu
				if (inService)
				{
					//Service Mode Help Menu - Should not show up, requires being in Service Mode
					cout << "Help Menu? Service Mode" << endl;

				}
				else
				{
					//Normal Mode Help Menu
					cout << "Help Menu - Normal Mode" << endl;
					cout << "help - Displays the help menu" << endl;
					cout << "unlock <password> - TECHNICIAN ONLY: Switches the Vending Machine to Service Mode when the correct password is input" << endl;
					cout << "coin <type> - Insert a coin. Accepts a nickel, dime, or quarter." << endl;
					cout << "bill <type> - Insert a bill. Accepts a $1 or a $5 (input 1 or 5, respectively.)" << endl;
					cout << "buy <soda> - Purchase a soda for 75 cents. Types of soda are cola, pepsi, rc, jolt, and faygo." << endl;
				}
			}
			break;

			case 2:
			{
				// Unlock
				if (specific == thePass)
				{
					inService = true;
				}
				else
				{
					cout << "Incorrect password." << endl;
				}
			}
			break;

			case 3:
			{

				// Insert Coins

				// Convert 1st parameter to lowercase
				specific = wordToLow(specific);
				if (specific == "5" || specific == "nickel")
				{
					// Nickel Inserted
					depMoney += 5;
					stockNickel++;
				}
				else if (specific == "10" || specific == "dime")
				{
					// Dime Inserted
					depMoney += 10;
					stockDimes++;
				}
				else if (specific == "25" || specific == "quarter")
				{
					// Quarter Inserted
					depMoney += 25;
					stockQuart++;
				}
				else
				{
					// Invalid Coin Insertion
					cout << "Coin not accepted.\n";
				}

				cout << "Inserted Money: $" << depMoney / 100 << "." << (((depMoney % 100) > 9) ? "" : "0") << (depMoney % 100) << endl;
			}
			break;

			case 4:
			{

				// Insert Bills

				// Convert 1st parameter to lowercase
				// specific = wordToLow(specific);
				if (specific == "1")
				{
					// Insert $1
					depMoney += 100;
					invGeorge++;
				}
				else if (specific == "5")
				{
					// Insert $5
					depMoney += 500;
					invAbe++;
				}
				else
				{
					// Invalid Bill Insertion
					cout << "Bill not accepted.\n";
				}

				cout << "Inserted Money: $" << depMoney / 100 << "." << (((depMoney % 100) > 9) ? "" : "0") << (depMoney % 100) << endl;
			}
			break;

			case 5:
			{

				// Buy Cola

				specific = wordToLow(specific);
				// If the parameter is one of the available soda types
				if (specific == "cola" || specific == "pepsi" || specific == "rc" || specific == "jolt" || specific == "faygo")
				{
					// If there is enough money inserted
					if (depMoney >= 75)
					{

						reggie = makeChange(depMoney, stockNickel, stockDimes, stockQuart, invGeorge, invAbe);
						// If change could be made
						if (reggie.answer[0] == 1)
						{
							// cout << "Yippee!\n";
							// If there is at least one cup
							if (invCups > 0)
							{

								switch (specific[0])
								{
								case 'c': //cola
								{
									// If there is at least 1 Coca-Cola Can
									if (colaCans > 0)
									{
										cout << "Returning change..." << endl;
										// Return change, removing bills and coins from inventory as needed
										if (reggie.answer[5] > 0)
										{
											cout << reggie.answer[5] << " $5 Bills" << endl;
											invAbe -= reggie.answer[5];
										}

										if (reggie.answer[4] > 0)
										{
											cout << reggie.answer[4] << " $1 Bills" << endl;
											invGeorge -= reggie.answer[4];
										}

										if (reggie.answer[3] > 0)
										{
											cout << reggie.answer[3] << " Quarters" << endl;
											stockQuart -= reggie.answer[3];
										}

										if (reggie.answer[2] > 0)
										{
											cout << reggie.answer[2] << " Dimes" << endl;
											stockDimes -= reggie.answer[2];
										}

										if (reggie.answer[1] > 0)
										{
											cout << reggie.answer[1] << " Nickels" << endl;
											stockNickel -= reggie.answer[1];
										}

										// Resets the customer deposit
										depMoney = 0;

										// A cup is dispensed, thus removed from inventory
										cout << "Setting cup..." << endl;
										invCups--;

										// A can is dispensed, thus removed from inventory
										cout << "Dispensing Coca-Cola..." << endl;
										colaCans--;

									}
									else
									{
										cout << "Sold out!" << endl;
									}
								}
								break;

								case 'p': //pepsi
								{
									if (pepsiCans > 0)
									{
										cout << "Returning change..." << endl;
										// Return change, removing bills and coins from inventory as needed
										if (reggie.answer[5] > 0)
										{
											cout << reggie.answer[5] << " $5 Bills" << endl;
											invAbe -= reggie.answer[5];
										}

										if (reggie.answer[4] > 0)
										{
											cout << reggie.answer[4] << " $1 Bills" << endl;
											invGeorge -= reggie.answer[4];
										}

										if (reggie.answer[3] > 0)
										{
											cout << reggie.answer[3] << " Quarters" << endl;
											stockQuart -= reggie.answer[3];
										}

										if (reggie.answer[2] > 0)
										{
											cout << reggie.answer[2] << " Dimes" << endl;
											stockDimes -= reggie.answer[2];
										}

										if (reggie.answer[1] > 0)
										{
											cout << reggie.answer[1] << " Nickels" << endl;
											stockNickel -= reggie.answer[1];
										}

										// Resets the customer deposit
										depMoney = 0;

										// A cup is dispensed, thus removed from inventory
										cout << "Setting cup..." << endl;
										invCups--;

										// A can is dispensed, thus removed from inventory
										cout << "Dispensing Pepsi..." << endl;
										pepsiCans--;
									}
									else
									{
										cout << "Sold out!" << endl;
									}
								}
								break;

								case 'r': //rc
								{
									if (rcCans > 0)
									{
										cout << "Returning change..." << endl;
										// Return change, removing bills and coins from inventory as needed
										if (reggie.answer[5] > 0)
										{
											cout << reggie.answer[5] << " $5 Bills" << endl;
											invAbe -= reggie.answer[5];
										}

										if (reggie.answer[4] > 0)
										{
											cout << reggie.answer[4] << " $1 Bills" << endl;
											invGeorge -= reggie.answer[4];
										}

										if (reggie.answer[3] > 0)
										{
											cout << reggie.answer[3] << " Quarters" << endl;
											stockQuart -= reggie.answer[3];
										}

										if (reggie.answer[2] > 0)
										{
											cout << reggie.answer[2] << " Dimes" << endl;
											stockDimes -= reggie.answer[2];
										}

										if (reggie.answer[1] > 0)
										{
											cout << reggie.answer[1] << " Nickels" << endl;
											stockNickel -= reggie.answer[1];
										}

										// Resets the customer deposit
										depMoney = 0;

										// A cup is dispensed, thus removed from inventory
										cout << "Setting cup..." << endl;
										invCups--;

										// A can is dispensed, thus removed from inventory
										cout << "Dispensing RC..." << endl;
										rcCans--;
									}
									else
									{
										cout << "Sold out!" << endl;
									}
								}
								break;

								case 'j': //jolt
								{
									if (joltCans > 0)
									{
										cout << "Returning change..." << endl;
										// Return change, removing bills and coins from inventory as needed
										if (reggie.answer[5] > 0)
										{
											cout << reggie.answer[5] << " $5 Bills" << endl;
											invAbe -= reggie.answer[5];
										}

										if (reggie.answer[4] > 0)
										{
											cout << reggie.answer[4] << " $1 Bills" << endl;
											invGeorge -= reggie.answer[4];
										}

										if (reggie.answer[3] > 0)
										{
											cout << reggie.answer[3] << " Quarters" << endl;
											stockQuart -= reggie.answer[3];
										}

										if (reggie.answer[2] > 0)
										{
											cout << reggie.answer[2] << " Dimes" << endl;
											stockDimes -= reggie.answer[2];
										}

										if (reggie.answer[1] > 0)
										{
											cout << reggie.answer[1] << " Nickels" << endl;
											stockNickel -= reggie.answer[1];
										}

										// Resets the customer deposit
										depMoney = 0;

										// A cup is dispensed, thus removed from inventory
										cout << "Setting cup..." << endl;
										invCups--;

										// A can is dispensed, thus removed from inventory
										cout << "Dispensing Jolt..." << endl;
										joltCans--;
									}
									else
									{
										cout << "Sold out!" << endl;
									}
								}
								break;

								case 'f': //faygo
								{
									if (faygoCans > 0)
									{
										cout << "Returning change..." << endl;
										// Return change, removing bills and coins from inventory as needed
										if (reggie.answer[5] > 0)
										{
											cout << reggie.answer[5] << " $5 Bills" << endl;
											invAbe -= reggie.answer[5];
										}

										if (reggie.answer[4] > 0)
										{
											cout << reggie.answer[4] << " $1 Bills" << endl;
											invGeorge -= reggie.answer[4];
										}

										if (reggie.answer[3] > 0)
										{
											cout << reggie.answer[3] << " Quarters" << endl;
											stockQuart -= reggie.answer[3];
										}

										if (reggie.answer[2] > 0)
										{
											cout << reggie.answer[2] << " Dimes" << endl;
											stockDimes -= reggie.answer[2];
										}

										if (reggie.answer[1] > 0)
										{
											cout << reggie.answer[1] << " Nickels" << endl;
											stockNickel -= reggie.answer[1];
										}

										// Resets the customer deposit
										depMoney = 0;

										// A cup is dispensed, thus removed from inventory
										cout << "Setting cup..." << endl;
										invCups--;

										// A can is dispensed, thus removed from inventory
										cout << "Dispensing Faygo..." << endl;
										faygoCans--;
									}
									else
									{
										cout << "Sold out!" << endl;
									}
								}
								break;

								}
							}
							else
							{
								cout << "Cups are out of stock, please contact a technician." << endl;
							}
						}
						else
						{
							cout << "Change could not be made, please contact a technician." << endl;
						}
					}
					else
					{
						cout << "Insufficient payment inserted..." << endl;
					}
				}
				else
				{
					cout << "That type of soda is not available at this vending machine!" << endl;
				}


			}
			break;

			default:
			{
				cout << "Invalid command" << endl;
			}

			}

			// Loops into a normal mode input if not unlocked
			if (!inService)
			{
				cout << "[NORMAL MODE]>";
				getline(cin, wholeLine);

				order = lineToCom(wholeLine);
				// Make commands case insensitive
				order = wordToLow(order);

				specific = lineToSpec(wholeLine);
				details = lineToDet(wholeLine);

				//Replace this with the option function
				option = comToOptN(order);
			}
			// Loops into a service mode input if unlocked
			else if (inService)
			{
				cout << "[SERVICE MODE]>";
				getline(cin, wholeLine);

				order = lineToCom(wholeLine);
				// Make commands case insensitive
				order = wordToLow(order);

				specific = lineToSpec(wholeLine);
				details = lineToDet(wholeLine);

				//Replace this with the option function
				option = comToOptS(order);
			}

		}
		else
		{
			// Getting to this requires that inService is neither true nor false. Exits the program.
			cout << "[IMPOSSIBLE MODE]>";
			wholeLine = "exit";
		}

	}


	return 0;
}

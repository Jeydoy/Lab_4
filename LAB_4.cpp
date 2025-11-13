// Lab_4 
// Variant 7 
// Lysenko Evhenii K-27

#include <iostream>
#include <vector>
#include <string>
#include <mutex>
#include <random>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <thread>
#include <shared_mutex>
#include <barrier>
#include <functional>
#include <chrono>

const int MFields = 3;
const int OperationsPerFile = 234567;

class OptimizedStructure {
private:
	int M;
	std::vector<int> Data;
	mutable std::vector<std::shared_mutex> FieldMutexes;

public:
	OptimizedStructure(int NumFields) : M(NumFields), Data(NumFields, 0), FieldMutexes(NumFields) {}

	int Read(int Index) {
		if (Index < 0 || Index >= M) 
		{
			throw std::out_of_range("Read Index out of range!");
		}
		std::shared_lock Lock(FieldMutexes[Index]);
		return Data[Index];
	}

	void Write(int Index, int Value) {
		if (Index < 0 || Index >= M) 
		{
			throw std::out_of_range("Write Index out of range!");
		}
		std::unique_lock Lock(FieldMutexes[Index]);
		Data[Index] = Value;
	}

	operator std::string() const {
		std::vector <std::unique_lock<std::shared_mutex>> Locks;
		Locks.reserve(M);
		for  (int i = 0; i<M;++i)
		{
			Locks.emplace_back(FieldMutexes[i], std::defer_lock);
		}

		std::lock (Locks[0], Locks[1], Locks[2]);
	
		std::stringstream SS;
		SS << "[";
		for (int i = 0; i < M; i++)
		{
			SS << Data[i] << (i == M - 1 ? "" : ", ");
		}
		SS << "]";
		return SS.str();
	}
};

void GenerateFile(const std::string& filename, int NumOps) {
	std::ofstream out(filename);
	if (!out) {
		std::cerr << "Failed to open" << filename << "for writing !\n";
		return;
	}

	std::mt19937 Rng(std::random_device{}());

	std::vector<double> Probabilities = {
		0.05,
		0.05,
		0.30,
		0.05,
		0.24,
		0.01,
		0.30 
	};

	std::discrete_distribution<> OpDist(Probabilities.begin(), Probabilities.end());
	std::uniform_int_distribution<int> ValDist(1, 100);

	for (int i = 0; i < NumOps; i++)
	{
		int OpType = OpDist(Rng);
		switch (OpType) {
		case 0: out << "read 0\n"; break;
		case 1: out << "write 0 "<<ValDist(Rng)<<"\n"; break;
		case 2: out << "read 1\n"; break;
		case 3: out << "write 1 " << ValDist(Rng) << "\n"; break;
		case 4: out << "read 2\n"; break;
		case 5: out << "write 2 " << ValDist(Rng) << "\n"; break;
		case 6: out << "string\n"; break;
		}
	}
}

void GenerateEqualDistFile(const std::string& filename, int NumOps, int M) {
	std::ofstream Out(filename);
	if (!Out) {
		std::cerr << "Failed to open" << filename << "for writing !\n";
		return;
	}

	std::mt19937 Rng(std::random_device{}());

	int NumOpTypes = 2 * M + 1;

	std::uniform_int_distribution<int> OpDist(0, NumOpTypes - 1);
	std::uniform_int_distribution<int> ValDist(1, 100);

	for (int i = 0; i < NumOps; i++)
	{
		int OpType = OpDist(Rng);
		if (OpType == NumOpTypes - 1) {
			Out << "string\n";
		}
		else {
			int Field = OpType / 2;
			bool IsWrite = (OpType % 2 == 1);
			if (IsWrite) {
				Out << "write " << Field << " " << ValDist(Rng) << "\n";
			}
			else {
				Out << "read " << Field << "\n";
			}
		}
	}
}

void GenerateGenericFile(const std::string& filename, int NumOps, int M, double PWriteAny, double PReadAny, double PString) {
	std::ofstream Out(filename);
	if (!Out) {
		std::cerr << "Failed to open" << filename << "for writing !\n";
		return;
	}

	std::mt19937 Rng(std::random_device{}());
	std::discrete_distribution<> OpDist({ PWriteAny, PReadAny, PString });
	std::uniform_int_distribution<int> FieldDist(0, M - 1);
	std::uniform_int_distribution<int> ValDist(1, 100);

	for (int i = 0; i < NumOps; i++)
	{
		int OpType = OpDist(Rng);
		int Field = FieldDist(Rng);

		switch (OpType) {
		case 0: Out << "write " << Field << " " << ValDist(Rng) << "\n"; break;
		case 1: Out << "read " << Field << "\n"; break;
		case 2: Out << "string\n"; break;
		}
	}

}

void WorkerFunction(std::string filename, OptimizedStructure& DS, std::barrier<>& SyncBarrier) {
	std::vector<std::string> Lines;
	std::ifstream in(filename);
	if (!in) {
		std::cerr << "Thread failed to open file !" << filename << "\n";
		SyncBarrier.arrive_and_drop();
		return;
	}

	std::string Line;
	while (std::getline(in, Line)) {
		Lines.push_back(Line);
	}
	in.close();

	volatile int ReadResult = 0;
	volatile size_t StringHash = 0;

	SyncBarrier.arrive_and_wait();

	for (const auto& i : Lines) {
		std::stringstream SS(i);
		std::string Command;
		SS >> Command;
		if (Command == "write") {
			int Index, Value;
			SS >> Index >> Value;
			DS.Write(Index, Value);
		}
		else if(Command=="read"){
			int Index;
			SS >> Index;
			ReadResult = DS.Read(Index);

		}
		else if (Command == "string") {
			std::string S = (std::string)DS;
			StringHash = std::hash<std::string>{}(S);
		}
	}
	
	(void)ReadResult;
	(void)StringHash;

	SyncBarrier.arrive_and_wait();
}

void RunTest(const std::string& TestName, int NumThreads, const std::string& FilePrefix) {
	std::cout << " " << std::setw(30) << std::left << TestName << " (" << NumThreads << " thread(S)): ";

	OptimizedStructure DS(MFields);
	std::barrier<> SyncBarrier(NumThreads + 1);
	std::vector<std::thread> Threads;

	for (int i = 0; i < NumThreads; ++i) {
		std::string filename = FilePrefix + "_" + std::to_string(i) + ".txt";
		Threads.emplace_back(WorkerFunction, filename, std::ref(DS), std::ref(SyncBarrier));
	}

	SyncBarrier.arrive_and_wait();

	auto StartTime = std::chrono::high_resolution_clock::now();

	SyncBarrier.arrive_and_wait();

	auto EndTime = std::chrono::high_resolution_clock::now();

	for (auto& t : Threads) {
		t.join();
	}

	auto Duration = std::chrono::duration_cast<std::chrono::milliseconds>(EndTime - StartTime);
	std::cout << std::setw(5) << std::right << Duration.count() << "ms\n";
}

int main() {
	std::cout << std::fixed << std::setprecision(2);
	std::cout << "Generating test files (m=3, " << OperationsPerFile << "ops/file)...\n";

	for (int i = 0; i < 3; ++i) {
		std::string Suffix = "_" + std::to_string(i) + ".txt";
		GenerateFile("case_a" + Suffix, OperationsPerFile);
		GenerateEqualDistFile("case_b" + Suffix, OperationsPerFile, MFields);
		GenerateGenericFile("case_c" + Suffix, OperationsPerFile, MFields, 0.05, 0.05, 0.90);
	}
	std::cout << "File generation complete.\n\n";
	std::cout << "--- Running Performance Tests (Variant 7) ---\n";
	RunTest("Case A (Variant 7)", 1, "case_a");
	RunTest("Case A (Variant 7)", 2, "case_a");
	RunTest("Case A (Variant 7)", 3, "case_a");
	std::cout << "---------------------------------\n";

	
	RunTest("Case B (Equal Distribution)", 1, "case_b");
	RunTest("Case B (Equal Distribution)", 2, "case_b");
	RunTest("Case B (Equal Distribution)", 3, "case_b");
	std::cout << "---------------------------------\n";


	RunTest("Case C (String Heavy)", 1, "case_c");
	RunTest("Case C (String Heavy)", 2, "case_c");
	RunTest("Case C (String Heavy)", 3, "case_c");
	std::cout << "---------------------------------\n";

	std::cout << "\nTest run complete.\n";

	return 0;
}


class Packet {
    public:
        int run() {
            return run_internal();
        }
    private:
        int run_internal();
};

int main() {
    Packet packet;

    return 0;
}

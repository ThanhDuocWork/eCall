package ServiceInterface;

interface ServiceInterface
{
    int send_command(int id, String payload);
    void register_receiver(in IBinder binder);
}

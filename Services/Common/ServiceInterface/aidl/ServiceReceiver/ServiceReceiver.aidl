package ServiceReceiver;

interface ServiceReceiver
{
    oneway void on_response(int id, int seq, int result, String payload);
    oneway void on_notify(int id, String payload);
}

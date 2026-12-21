// Diagnostic native peer for the unchanged preflight server fixture. It has no
// LUI runtime dependency and does not replace the historical Python baseline.
#include <asio.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#endif
namespace {
using Clock=std::chrono::steady_clock;using Tcp=asio::ip::tcp;using Json=nlohmann::json;
double Ms(Clock::time_point A,Clock::time_point B){return std::chrono::duration<double,std::milli>(B-A).count();}
struct Request {int Index;Clock::time_point Scheduled;};
struct Result {int Index;bool Ok=false;double Queue=0,Connect=0,Body=0,Total=0;};
Result Echo(const Request& Item,unsigned short Port,bool SelectConnect) {
    Result Value;Value.Index=Item.Index;const auto Started=Clock::now();Value.Queue=Ms(Item.Scheduled,Started);
    asio::io_context Io;Tcp::socket Socket(Io);asio::steady_timer Deadline(Io);bool Finished=false;
    const auto Payload="Synthetic-"+std::to_string(Item.Index)+std::string(1,'\0')+[] {std::string B;for(int I=0;I<32;++I)B.push_back(char(I));return B;}();
    const auto Wire="POST /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: "+std::to_string(Payload.size())+"\r\nConnection: close\r\n\r\n"+Payload;
    std::string Received;std::array<char,8192> Buffer{};Clock::time_point Connected{};
    auto Complete=[&](bool Ok){if(Finished)return;Finished=true;Value.Ok=Ok;const auto Now=Clock::now();Value.Total=Ms(Item.Scheduled,Now);if(Connected!=Clock::time_point{})Value.Body=Ms(Connected,Now);asio::error_code Error;Deadline.cancel();Socket.close(Error);};
    std::function<void()> Read;
    Read=[&]{Socket.async_read_some(asio::buffer(Buffer),[&](const asio::error_code& Error,size_t Count){
        if(Finished)return;
        Received.append(Buffer.data(),Count);const auto Split=Received.find("\r\n\r\n");
        if(Received.size()>16384){Complete(false);return;}
        if(Split!=std::string::npos && Received.size()>=Split+4+Payload.size()) {Complete(Received.rfind("HTTP/1.1 200 ",0)==0 && Received.substr(Split+4)==Payload);return;}
        if(Error){Complete(false);return;}Read();
    });};
    Deadline.expires_after(std::chrono::seconds(3));Deadline.async_wait([&](const asio::error_code& Error){if(!Error)Complete(false);});
    auto ConnectedHandler=[&](const asio::error_code& Error){
        if(Finished)return;if(Error){Complete(false);return;}Connected=Clock::now();Value.Connect=Ms(Started,Connected);
        asio::error_code Ignored;Socket.set_option(Tcp::no_delay(true),Ignored);
        asio::async_write(Socket,asio::buffer(Wire),[&](const asio::error_code& Why,size_t){if(Finished)return;if(Why){Complete(false);return;}Read();});
    };
    if(SelectConnect) {
#if defined(_WIN32)
        // CPython's timeout sockets use connect + select, whereas Asio's IOCP
        // peer uses ConnectEx. Keep the HTTP path and native arrival loop equal.
        asio::error_code Error;Socket.open(Tcp::v4(),Error);
        if(Error){Complete(false);return Value;}
        Socket.non_blocking(true,Error);if(Error){Complete(false);return Value;}
        sockaddr_in Address{};Address.sin_family=AF_INET;Address.sin_port=htons(Port);Address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        int Status=::connect(Socket.native_handle(),reinterpret_cast<const sockaddr*>(&Address),sizeof(Address));
        if(Status==SOCKET_ERROR && WSAGetLastError()==WSAEWOULDBLOCK) {
            fd_set Writable,Exceptional;FD_ZERO(&Writable);FD_ZERO(&Exceptional);
            FD_SET(Socket.native_handle(),&Writable);FD_SET(Socket.native_handle(),&Exceptional);timeval Timeout{3,0};
            Status=::select(0,nullptr,&Writable,&Exceptional,&Timeout);
            int Failure=0,Size=sizeof(Failure);
            if(Status>0 && !::getsockopt(Socket.native_handle(),SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&Failure),&Size) && !Failure)Status=0;else Status=SOCKET_ERROR;
        }
        if(Status==SOCKET_ERROR){Complete(false);return Value;}
        ConnectedHandler({});
#else
        Complete(false);return Value;
#endif
    } else Socket.async_connect({asio::ip::make_address("127.0.0.1"),Port},ConnectedHandler);
    Io.run();return Value;
}
Json Distribution(std::vector<double> Values) {
    std::sort(Values.begin(),Values.end());if(Values.empty())return {{"Samples",0}};
    auto P=[&](size_t Percent){return Values[(Values.size()*Percent+99)/100-1];};
    return {{"Samples",Values.size()},{"MedianMs",P(50)},{"P95Ms",P(95)},{"P99Ms",P(99)},{"MaxMs",Values.back()}};
}
}
int main(int Count,char** Arguments) {
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
#endif
    try {
        if(Count!=6 && Count!=7)return 2;
        const bool SelectConnect=Count==7 && std::string(Arguments[6])=="Select";
        if(Count==7 && !SelectConnect)return 2;
        const auto Port=std::stoul(Arguments[1]),Seconds=std::stoul(Arguments[2]),Rate=std::stoul(Arguments[3]),Clients=std::stoul(Arguments[4]);
        if(!Port||Port>65535||!Seconds||Seconds>3600||!Rate||Rate>10000||!Clients||Clients>64||Seconds*Rate>1000000)return 2;
        std::mutex Mutex;std::condition_variable Changed;std::deque<Request> Queue;std::vector<Result> Results;size_t Outstanding=0,Rejected=0;bool Stopping=false;
        const size_t Planned=Seconds*Rate;Results.reserve(Planned);std::vector<std::thread> Workers;
        for(size_t Index=0;Index<Clients;++Index)Workers.emplace_back([&]{for(;;){Request Item;
            {std::unique_lock<std::mutex> Lock(Mutex);Changed.wait(Lock,[&]{return Stopping||!Queue.empty();});if(Queue.empty())return;Item=Queue.front();Queue.pop_front();}
            Result Value;try{Value=Echo(Item,static_cast<unsigned short>(Port),SelectConnect);}catch(...){Value.Index=Item.Index;Value.Total=Ms(Item.Scheduled,Clock::now());}
            {std::lock_guard<std::mutex> Lock(Mutex);Results.push_back(Value);--Outstanding;}
        }});
        const auto Started=Clock::now();
        for(size_t Index=0;Index<Planned;++Index) {
            const auto Scheduled=Started+std::chrono::nanoseconds(static_cast<long long>(1000000000ull*Index/Rate));std::this_thread::sleep_until(Scheduled);
            {std::lock_guard<std::mutex> Lock(Mutex);if(Outstanding>=64){++Rejected;continue;}++Outstanding;Queue.push_back({static_cast<int>(Index),Scheduled});}Changed.notify_one();
        }
        {std::lock_guard<std::mutex> Lock(Mutex);Stopping=true;}Changed.notify_all();for(auto& Worker:Workers)Worker.join();
        std::sort(Results.begin(),Results.end(),[](const Result& A,const Result& B){return A.Index<B.Index;});
        std::vector<double> Total,QueueTimes,Connect,Body;Json Rows=Json::array();size_t Failed=0;
        for(const auto& Value:Results){Rows.push_back({{"Index",Value.Index},{"Ok",Value.Ok},{"EndToEndMs",Value.Total},{"QueueMs",Value.Queue},{"ConnectMs",Value.Connect},{"ConnectToBodyMs",Value.Body}});
            if(Value.Ok){Total.push_back(Value.Total);QueueTimes.push_back(Value.Queue);Connect.push_back(Value.Connect);Body.push_back(Value.Body);}else ++Failed;}
        Json Report{{"Scope","Native client attribution; same server fixture, separate peer implementation"},{"ConnectionApi",SelectConnect?"WinSockConnectSelect":"AsioAsyncConnect"},{"Planned",Planned},{"Admitted",Results.size()},{"Rejected",Rejected},{"Failed",Failed},{"Seconds",Seconds},{"Rate",Rate},{"Clients",Clients},{"ElapsedSeconds",Ms(Started,Clock::now())/1000},
            {"EndToEnd",Distribution(Total)},{"Queue",Distribution(QueueTimes)},{"Connect",Distribution(Connect)},{"ConnectToBody",Distribution(Body)},{"Rows",Rows},{"Passed",!Failed&&!Rejected&&Results.size()==Planned}};
        std::ofstream Output(Arguments[5]);Output<<Report.dump(2);std::printf("[LUI:ClientProbe] Planned=%zu Completed=%zu Failed=%zu Rejected=%zu\n",Planned,Results.size(),Failed,Rejected);
        return Report.at("Passed").get<bool>()?0:1;
    } catch(...){std::fputs("[LUI:ClientProbe] Failed\n",stderr);return 1;}
}

#pragma once
// Claim entire process groups, preserving the first-seen order within each PID.
// The caller participates, so a pool allocation failure just runs serially.
template<class Fn>
void dispatchByPid(const std::vector<DWORD>& pids,Fn run){
    if(pids.empty())return;
    std::map<DWORD,size_t> index;
    std::vector<std::vector<size_t>> groups;
    for(size_t i=0;i<pids.size();++i){
        auto r=index.emplace(pids[i],groups.size());
        if(r.second)groups.emplace_back();
        groups[r.first->second].push_back(i);
    }
    struct Batch {
        const std::vector<std::vector<size_t>>& groups;
        Fn& run;
        volatile LONG cursor=0;
        void drain(){
            for(;;){
                size_t n=InterlockedIncrement(&cursor)-1;
                if(n>=groups.size())return;
                for(auto i:groups[n])run(i);
            }
        }
        static void CALLBACK worker(PTP_CALLBACK_INSTANCE,void* ctx,PTP_WORK){
            static_cast<Batch*>(ctx)->drain();
        }
    } batch{groups,run};
    auto work=groups.size()>1?CreateThreadpoolWork(Batch::worker,&batch,nullptr):nullptr;
    if(work)for(size_t i=1;i<std::min<size_t>(4,groups.size());++i)SubmitThreadpoolWork(work);
    batch.drain();
    if(work){
        WaitForThreadpoolWorkCallbacks(work,FALSE);
        CloseThreadpoolWork(work);
    }
}

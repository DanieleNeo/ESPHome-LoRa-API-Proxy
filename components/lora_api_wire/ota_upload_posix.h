#pragma once
#include "ota_supervisor.h"
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <string>
#include <vector>
namespace esphome::lora_api_wire::ota {
// POSIX reference adapter. Use a private, trusted directory, single serialized
// writer, and a filesystem with fsync + atomic rename semantics. No HTTP or
// ESPHome VFS compatibility is implied. Never accept a client-supplied path.
class AtomicFile {
 public:
 explicit AtomicFile(std::string path):path_(std::move(path)){}
 AtomicFile(const AtomicFile&)=delete;AtomicFile& operator=(const AtomicFile&)=delete;
 ~AtomicFile(){abort();}
 bool begin(){if(fd_>=0||!temp_.empty())return false;std::string t=path_+".tmp.XXXXXX";std::vector<char> n(t.begin(),t.end());n.push_back(0);fd_=mkstemp(n.data());if(fd_<0)return false;temp_=n.data();return true;}
 bool append(const uint8_t *p,size_t n){if(fd_<0||!p||!n)return false;while(n){ssize_t k=::write(fd_,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return false;p+=k;n-=size_t(k);}return true;}
 bool seal(){if(fd_<0)return false;bool ok=::fsync(fd_)==0;int fd=fd_;fd_=-1;return ::close(fd)==0&&ok;}
 const std::string &temporary()const{return temp_;}
 bool publish(){if(fd_>=0||temp_.empty()||::rename(temp_.c_str(),path_.c_str())!=0)return false;temp_.clear();auto slash=path_.find_last_of('/');std::string parent=slash==std::string::npos?".":slash==0?"/":path_.substr(0,slash);int fd=::open(parent.c_str(),O_RDONLY|O_DIRECTORY);if(fd<0)return false;bool ok=::fsync(fd)==0;return ::close(fd)==0&&ok;}
 void abort(){if(fd_>=0){::close(fd_);fd_=-1;}if(!temp_.empty()){::unlink(temp_.c_str());temp_.clear();}}
 private:std::string path_,temp_;int fd_=-1;
};
class PosixJobStore {
 public:explicit PosixJobStore(std::string path):path_(std::move(path)){}
 JobLoad load(JobRecord &r){FILE *f=std::fopen(path_.c_str(),"rb");if(!f)return errno==ENOENT?JobLoad::Missing:JobLoad::Error;bool ok=std::fread(r.data(),1,r.size(),f)==r.size()&&std::fgetc(f)==EOF&&!std::ferror(f);if(std::fclose(f)!=0)ok=false;return ok?JobLoad::Present:JobLoad::Error;}
 bool save(const JobRecord &r){AtomicFile f(path_);return f.begin()&&f.append(r.data(),r.size())&&f.seal()&&f.publish();}
 private:std::string path_;
};
// Bounded streaming ingress for a trusted local caller. Authentication of the
// uploader must be implemented by the eventual device endpoint, not by a
// client-provided boolean. The signed target is independently authorized here.
class PosixBundleUpload {
 public:PosixBundleUpload(std::string path,size_t limit):file_(std::move(path)),limit_(limit){}
 bool begin(size_t size,bool locally_authorized){if(active_||!locally_authorized||size<16+MANIFEST_SIZE||size>limit_||!file_.begin())return false;expected_=size;written_=0;active_=true;return true;}
 bool append(size_t offset,const uint8_t *p,size_t n){if(!active_)return false;if(offset!=written_||!n||n>expected_-written_||!file_.append(p,n)){abort();return false;}written_+=n;return true;}
 template<class Crypto> bool finish(const Policy &policy,Crypto &crypto){if(!active_)return false;if(written_!=expected_||!file_.seal()){abort();return false;}auto source=FilePackageSource::open(file_.temporary().c_str(),limit_);auto bundle=FirmwareBundle::open(source,policy,crypto);const bool valid=bool(bundle);bundle.reset();source.reset();
  if(!valid){abort();return false;}const bool published=file_.publish();abort();return published;
 }
 void abort(){file_.abort();active_=false;expected_=written_=0;}
 private:AtomicFile file_;size_t limit_,expected_=0,written_=0;bool active_=false;
};
}

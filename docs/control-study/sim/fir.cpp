// estimates the response of the sensor incline to the heater (FIR, 1 s bins) from idle recordings
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
struct Seg{std::vector<double> T,u;};
Seg load(const char*f,double a,double b){Seg s;FILE*fp=fopen(f,"r");char l[128];fgets(l,128,fp);double t,T;int u;std::vector<double>ts,Ts,us;
 while(fgets(l,128,fp)){if(sscanf(l,"%lf,%lf,%d",&t,&T,&u)==3&&t>=a&&t<=b){ts.push_back(t);Ts.push_back(T);us.push_back(u);}}fclose(fp);
 for(size_t i=0;i+4<=ts.size();i+=4){s.T.push_back(Ts[i]);s.u.push_back((us[i]+us[i+1]+us[i+2]+us[i+3])/4);}return s;}
int main(){const int K=60;int P=K+2;
 std::vector<Seg> segs={load("../data/shot2.csv",4729,5280),load("../data/idle_kp13.csv",8,300),load("../data/last10.csv",18049,18320),load("../data/shot5.csv",858,1265),load("../data/shot4.csv",18137,18550),load("../data/shot3.csv",2063,2550)};
 std::vector<std::vector<double>> A(P,std::vector<double>(P+1,0));int rows=0;
 for(auto&s:segs)for(size_t n=K;n+1<s.T.size();n++){std::vector<double>x(P);for(int k=0;k<K;k++)x[k]=s.u[n-k];x[K]=1;x[K+1]=(s.T[n]-95)/10;double y=s.T[n+1]-s.T[n];
  for(int i=0;i<P;i++){for(int j=0;j<P;j++)A[i][j]+=x[i]*x[j];A[i][P]+=x[i]*y;}rows++;}
 // smoothness (second difference) and small ridge
 double lam=0.5;for(int k=1;k+1<K;k++){int id[3]={k-1,k,k+1};double w[3]={1,-2,1};for(int i=0;i<3;i++)for(int j=0;j<3;j++)A[id[i]][id[j]]+=lam*w[i]*w[j];}
 for(int i=0;i<K;i++)A[i][i]+=0.01;
 for(int i=0;i<P;i++){int piv=i;for(int r=i+1;r<P;r++)if(fabs(A[r][i])>fabs(A[piv][i]))piv=r;std::swap(A[i],A[piv]);for(int r=0;r<P;r++)if(r!=i){double f=A[r][i]/A[i][i];for(int c=i;c<=P;c++)A[r][c]-=f*A[i][c];}}
 std::vector<double>g(P);for(int i=0;i<P;i++)g[i]=A[i][P]/A[i][i];
 printf("rows %d  const %.4f  per10C %.4f\n",rows,g[K],g[K+1]);double cum=0;
 FILE*o=fopen("response.txt","w");for(int k=0;k<K;k++){cum+=g[k];fprintf(o,"%.6f\n",g[k]);if(k%2==0)printf("k=%2d g=%+.4f cum=%+.3f\n",k,g[k],cum);}fprintf(o,"%.6f\n%.6f\n",g[K],g[K+1]);fclose(o);
 // one step error
 double e2=0,v=0;int n2=0;for(auto&s:segs)for(size_t n=K;n+1<s.T.size();n++){double p=g[K]+g[K+1]*(s.T[n]-95)/10;for(int k=0;k<K;k++)p+=g[k]*s.u[n-k];double y=s.T[n+1]-s.T[n];e2+=(p-y)*(p-y);v+=y*y;n2++;}
 printf("1s incline: rms data %.4f, rms error %.4f\n",sqrt(v/n2),sqrt(e2/n2));}

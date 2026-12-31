// brew disturbance = measured incline minus the incline explained by the heater (shot5, old gains)
#include <cstdio>
#include <vector>
int main(int c,char**v){const int K=60;double g[K],gc,gT;FILE*f=fopen("response.txt","r");for(int k=0;k<K;k++)fscanf(f,"%lf",&g[k]);fscanf(f,"%lf%lf",&gc,&gT);fclose(f);
 f=fopen(v[1],"r");double a=atof(v[2]),b=atof(v[3]);char l[128];fgets(l,128,f);double t,T;int u;std::vector<double>ts,Ts,us;while(fgets(l,128,f))if(sscanf(l,"%lf,%lf,%d",&t,&T,&u)==3){ts.push_back(t);Ts.push_back(T);us.push_back(u);}
 std::vector<double>t1,T1,u1;for(size_t i=0;i+4<=ts.size();i+=4){t1.push_back(ts[i]);T1.push_back(Ts[i]);u1.push_back((us[i]+us[i+1]+us[i+2]+us[i+3])/4);}
 double sum=0;for(size_t n=K;n+1<T1.size();n++){if(t1[n]<a||t1[n]>b)continue;double p=gc+gT*(T1[n]-95)/10;for(int k=0;k<K;k++)p+=g[k]*u1[n-k];double d=T1[n+1]-T1[n]-p;printf("%.4f\n",d);sum+=d;fprintf(stderr,"%.0f %.2f %+.3f\n",t1[n],T1[n],d);}
 fprintf(stderr,"sum %.2f\n",sum);}

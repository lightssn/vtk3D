# vtk3D
基于qt+vtk的ct切片读取重建程序
	输入mhd数据
	轴状、冠状、矢状三切片视图
	皮肤/骨骼三维模型，可导出为stl
	后台执行读取数据、表面重建、平滑
	可设置平滑迭代数（0–100，默认 15）

#依赖
	vcpkg install itk[vtk] --overlay-ports=C:\code\vtk3D\vcpkg-overlays\ports
	vcpkg install vtk[qt,opengl] (vcpkg的itk+vtk默认依赖vcpkg的qt6，qt5或源码qt需手动在vcpkg创vtk的自定义port，然后加--overlay-ports=.\port_custom)
	
#目录
	data/data.txt 数据说明
	vcpkg-overlays vcpkg自定义构建配置

#交互层
	#创建读取任务
		创建导入服务 ImportService
		创建进度服务 ProcessingService
		提交任务 TaskManager::submit(.., [path]{服务.work()}, []{回调})
	四视图 FourViewer : QWidget
		网格布局 QGridLayout 加三视图+三维视图 addWidget()
	#导入数据后更新视图
		位置 FourViewer::setData(
			SliceView::setImage(
				三视图 vtkImageViewer2::SetInputData()
			SurfaceView::setSurfaces(
				三维视图 vtkPolyDataMapper::SetInputData()
				
	切片视图 SliceView : QWidget
		#显示轴/冠/矢平面
		位置 SliceView 构造函数
		创建三维体素 vtkImageData 从itk转换而来
		
		创建垂直布局 new QVBoxLayout(this)
		创建vtk视图控件 new QVTKOpenGLNativeWidget(this)
		创建vtk渲染窗口 vtkGenericOpenGLRenderWindow
		创建切片集 vtkImageViewer2
		切片集设平面 SetSliceOrientation(n)
		切片集设体素数据 SetInputData(三维体素)
		
		创建点数组 vtkPoints
		创建三角网格 vtkPolyData 设点 SetPoints(点数组)
		创建映射器 vtkPolyDataMapper
		映射器设网格 SetInputData(三角网格)
		创建模型对象 vtkActor 添加映射器 SetMapper(映射器)
		
		切片集添加模型对象 GetRenderer()->AddActor
		控件添加窗口 setRenderWindow(窗口)
		切片集添加窗口 SetRenderWindow(窗口)
		布局添加控件 addWidget(控件)
		
		切片集渲染 Render()
		
		#拾取
		重写 eventFilter(QObject *object, QEvent *event)
			拿鼠标位置逻辑像素 QPointF static_cast<QMouseEvent *>(event)->position()
			判断是否命中 vtkCellPicker::Pick
			获取命中点世界物理坐标 vtkCellPicker::GetPickPosition()
			世界坐标→连续体素索引 TransformPhysicalPointToContinuousIndex
			连续体素索引→世界坐标 从而把坐标小数取整 TransformContinuousIndexToPhysicalPoint
			最终转体素整数索引+对应世界坐标
			
	三维视图 SurfaceView : QWidget
	#体渲染
		位置 SurfaceView 构造函数
		创建布局 控件 窗口 渲染器
		gpu体渲染映射器 vtkGPUVolumeRayCastMapper
		映射器设体素数据 SetInputData(vtkImageData)
			来源: ITK转换并重采样 与三SliceView共用
		创建采样器 透明器 传递器 体对象 并关联

	#体渲染切换
		位置 SurfaceView::setVolumeMode()
		检查 GPU 支持 IsRenderSupported(渲染窗口, 体渲染属性)
		切到体渲染：显示 vtkVolume，隐藏皮肤和骨骼 vtkActor
		切回表面：隐藏 vtkVolume，恢复皮肤和骨骼原先的显隐设置
		两种模式共用主渲染器和相机

	#体渲染调整预设与透明度
		位置 SurfaceView::updateVolumePreset()
		骨骼 / 软组织预设：重新设置颜色和不透明度控制点
		不透明度滑块：按比例缩放各点的不透明度
		灰度偏移：平移两条传递函数的灰度控制点

	#体渲染刷新
		视图状态改变后调用 scheduleRender()
		单次 QTimer 合并刷新请求
		定时器回调调用 m_window->Render()
		
	主题 ThemeManager
		QSettings读/存主题
		
#业务层
	项目管理 ProjectService
	导入 ImportService
		→ 数据层 itk读取单文件 序列文件
	处理 ProcessingService
		→ 算法层 预处理 分割 转vtk图像 提取等值面 平滑 简化 统计
	导出 ExportService
		→ 数据层 itk体数据导出单文件 vtk三角网格导出模型
	
#算法层
	ITK
	预处理 VolumePreprocessor::run
		去噪 中值滤波
		计算每维新像素数
		重采样到各向同性
	分割 修补 VolumeSegmenter::run
		灰度图阈值分割 转二值掩膜
		筛选连通域
		标签转二值掩膜
		形态学处理
	配准 VolumeRegistrator::run
		配准
		重采样
	
	VTK
	重采样成轴对齐 ImageBridge::forDisplay
		vtkImageData::GetBounds() 拿物理包围盒
		vtkImageData::GetSpacing() 拿三方向体素间距
		每维算体素数
		重采样 设为单位阵 即轴对齐 去掉原始旋转/斜切
	提取等值面 SurfaceReconstructor::run
	网格平滑 简化 法线 SurfaceProcessor::run
	ImagingAlgorithms
	
	界面
	魔术棒 selectRegion 点击像素周围阈值生成面积
		选取灰度
		使用队列进行四邻域区域生长
		有向边连接成闭合轮廓 去除共线多余点
		计算面积 检查有效性 area()
	轮廓提取
	距离和面积计算

#数据层
	ITK
	读单影像 .mhd .mha .nrrd .nifti
		参考 mhd格式说明.txt
		自定义itk图像类型 VolumeImage = itk::Image<float, 3>
		位置 VolumeReader
		ImageFileReader
	读DICOM序列
		位置 DicomReader
		分组排序实例 GDCMSeriesFileNames::New()
		检查dicom序列方向 尺寸 像素间距一致 hasVolumeGeometry
		根据itk像素分量类型创建读取器 readTyped
			调用 seriesComponent
				解码器实例 GDCMImageIO::New()
				只读dicom元数据 不读像素 itk::ReadImageInformation
				拿像素类型 itk::GetComponentType
				读斜率 GetRescaleSlope
				读截距 GetRescaleIntercept
				判断斜率截距是否float 是则使用float
			支持16位short 32位int, unsigned int, float
		读取序列 ImageSeriesReader
		
	#ITK转VTK
	位置 ImageBridge::forDisplay(
		vtkSmartPointer<vtkImageData> convert(
	输入 itk体数据体素图像 itk::Image<float, 3>->GetPointer()
	创建vtk三维体素 vtkImageData
	复制两边体素数组内存 std::memcpy(vtk体素->GetScalarPointer(), itk体素->GetBufferPointer(), 字节)
	传递空间方向信息
	Image->GetOrigin
	vtkImageData->SetDirectionMatrix
	
	VTK	
	导出标签影像 SegmentationWriter
		.mha .nii.gz .nrrd
	STL导出器 SurfaceWriter .stl .vtp .obj .ply
	
实际临床ct数据：
		每切片一个DICOM，含像素数据 检查 序列 患者坐标 层间距 重建参数元数据
		用 vtkDICOMImageReader 读取

#基础层
	任务 Task
	异步任务调度 TaskManager {
		事件 { 事件名 string
			工作 function<void(const Task &)>
			回调 function<void()> }
		队列 deque<事件>
		提交(名, 工作, 回调) 队列.push_back(...)
		}
	日志 Logger
	配置 Settings
	
#问题
如何处理倾斜扫描的序列
	GDCMSeriesFileNames分组 按 ImagePositionPatient 标签投影到法向排序 不能按文件名
	ImageSeriesReader+GDCMImageIO 自动写入 itk::Image的Direction origin spacing
	不重采样 带方向使用 避免插值损失
如何排序切片
	由 ImageOrientationPatient 的6方向余弦把 ImagePositionPatient 投影到法向量
如何处理切片间距不一致
	投影到法向量后看分布
	大部分相等 偶有2倍 缺片 可插值补片或报错
	差值为0 重复片 去重 保留最新
	随机波动10% 正常浮点误差
	两头密中间疏 正常螺旋CT 差异小用平均间距 差异大重采样到各向同性（三轴间距相等）/均匀网格（每轴自己间距相等）
	两个差值交替 混了两序列（定位/容积 平扫/增强）
	差值与 SliceThickness 不符 层有厚度 正常
	可开 SetUseSeriesDetails 重新分组
ITK 和 VTK 之间如何传递空间方向信息
	见 #ITK转VTK
如何保证测距结果正确
	必须先索引转物理坐标mm再求欧氏距离 TransformIndexToPhysicalPoint

	通知进度条
	十字线联动 防递归
	
	魔术棒怎么从点击位置开始按四邻域扩展
		使用队列(大小为切片像素总数)+广度优先搜索+lambda+for边遍历队列边调lambda加入队列
		Selection select
	
	预防和排查内存泄露
		qt父子对象、智能指针、任务回收、限制并发
		用vs内存快照分析
		
	平滑为何可能收缩或抹掉特征
	法线如何影响光照：法线是面方向向量，朝向光源亮，背向光源暗

#TODO
	读取影像时写死了窗宽2000 窗位1000 读取mha标签时会黑 需改成自由调节
	reader 错误检查、数据范围与维度检查
	文件损坏检查
	值得检查的是运行中关闭窗口：析构函数会对 QThread::create() 创建的线程调用 quit()、wait()；这里的计算函数没有运行线程事件循环，quit() 不会中断计算，wait() 会等它做完。线程对象依赖 finished → deleteLater() 回收，而 Qt 说明主事件循环停止后提交的延迟删除不会执行
	改皮肤阈值只重建皮肤，改骨骼阈值只重建骨骼，并加入防抖，让m_rebuildPending 合并排队请求里旧请求不执行
	透明度、显隐变化只重绘三维窗口
	体数据读完就先显示切片，表面继续在后台生成
	大网格交互时简化
